use rayon::prelude::*;
use serde::Deserialize;
use std::collections::BTreeMap;
use std::fs::File;
use std::io::{BufRead, BufReader};
use std::path::Path;

const DEFAULT_PERCENTILE: f64 = 95.0;

#[derive(Debug, Clone, Deserialize)]
pub struct LogRecord {
    pub timestamp: String,
    pub service: String,
    pub status: i64,
    pub latency: f64,
}

#[derive(Debug, Clone, Default)]
pub struct ServiceStats {
    pub count: i64,
    pub latencies: Vec<f64>,
    pub errors: i64,
}

#[derive(Debug, Clone, Default)]
pub struct StatusStats {
    pub count: i64,
    pub latencies: Vec<f64>,
}

#[derive(Debug, Clone, Default)]
pub struct AggregationState {
    pub total_records: i64,
    pub latencies: Vec<f64>,
    pub error_count: i64,
    pub by_service: BTreeMap<String, ServiceStats>,
    pub by_status: BTreeMap<String, StatusStats>,
}

impl AggregationState {
    pub fn add(&mut self, rec: &LogRecord) {
        self.total_records += 1;
        self.latencies.push(rec.latency);

        if rec.status >= 400 {
            self.error_count += 1;
        }

        let svc = self.by_service.entry(rec.service.clone()).or_default();
        svc.count += 1;
        svc.latencies.push(rec.latency);
        if rec.status >= 400 {
            svc.errors += 1;
        }

        let status_key = rec.status.to_string();
        let st = self.by_status.entry(status_key).or_default();
        st.count += 1;
        st.latencies.push(rec.latency);
    }

    pub fn merge(&mut self, other: AggregationState) {
        self.total_records += other.total_records;
        self.latencies.extend(other.latencies);
        self.error_count += other.error_count;

        for (name, data) in other.by_service {
            let target = self.by_service.entry(name).or_default();
            target.count += data.count;
            target.latencies.extend(data.latencies);
            target.errors += data.errors;
        }
        for (key, data) in other.by_status {
            let target = self.by_status.entry(key).or_default();
            target.count += data.count;
            target.latencies.extend(data.latencies);
        }
    }

    fn avg(values: &[f64]) -> f64 {
        if values.is_empty() {
            0.0
        } else {
            values.iter().sum::<f64>() / values.len() as f64
        }
    }

    fn nearest_rank_percentile(values: &[f64], p: f64) -> f64 {
        if values.is_empty() {
            return 0.0;
        }
        let mut sorted = values.to_vec();
        sorted.sort_by(|a, b| a.partial_cmp(b).unwrap());
        let n = sorted.len();
        let rank = (p / 100.0 * n as f64).ceil() as usize;
        let idx = rank.clamp(1, n);
        sorted[idx - 1]
    }

    fn format_double(value: f64, precision: u32) -> String {
        let factor = 10f64.powi(precision as i32);
        let rounded = (value * factor).round() / factor;
        let s = format!("{:.precision$}", rounded, precision = precision as usize);
        if let Some(_dot) = s.find('.') {
            let trimmed = s.trim_end_matches('0');
            if trimmed.ends_with('.') {
                format!("{}0", trimmed)
            } else {
                trimmed.to_string()
            }
        } else {
            format!("{}.0", s)
        }
    }

    pub fn to_json(&self, percentile: f64) -> String {
        let filtered = self.total_records;
        let avg_lat = Self::avg(&self.latencies);
        let p_lat = Self::nearest_rank_percentile(&self.latencies, percentile);
        let err_rate = if filtered > 0 {
            self.error_count as f64 / filtered as f64
        } else {
            0.0
        };

        let mut out = String::new();
        out.push_str("{\n");
        out.push_str(&format!("  \"total_records\": {},\n", self.total_records));
        out.push_str(&format!("  \"filtered_records\": {},\n", filtered));
        out.push_str(&format!("  \"avg_latency\": {},\n", Self::format_double(avg_lat, 2)));
        out.push_str(&format!(
            "  \"p{}_latency\": {},\n",
            percentile as u32,
            Self::format_double(p_lat, 2)
        ));
        out.push_str(&format!("  \"error_count\": {},\n", self.error_count));
        out.push_str(&format!(
            "  \"error_rate\": {},\n",
            Self::format_double(err_rate, 4)
        ));

        out.push_str("  \"by_service\": {\n");
        let mut first = true;
        for (name, data) in &self.by_service {
            if !first {
                out.push_str(",\n");
            }
            first = false;
            out.push_str(&format!("    \"{}\": {{\n", name));
            out.push_str(&format!("      \"count\": {},\n", data.count));
            out.push_str(&format!(
                "      \"avg_latency\": {},\n",
                Self::format_double(Self::avg(&data.latencies), 2)
            ));
            out.push_str(&format!(
                "      \"p95_latency\": {},\n",
                Self::format_double(Self::nearest_rank_percentile(&data.latencies, 95.0), 2)
            ));
            out.push_str(&format!("      \"errors\": {}\n", data.errors));
            out.push_str("    }");
        }
        out.push_str("\n  },\n");

        out.push_str("  \"by_status\": {\n");
        let mut first = true;
        for (key, data) in &self.by_status {
            if !first {
                out.push_str(",\n");
            }
            first = false;
            out.push_str(&format!("    \"{}\": {{\n", key));
            out.push_str(&format!("      \"count\": {},\n", data.count));
            out.push_str(&format!(
                "      \"avg_latency\": {}\n",
                Self::format_double(Self::avg(&data.latencies), 2)
            ));
            out.push_str("    }");
        }
        out.push_str("\n  }\n");
        out.push_str("}\n");

        out
    }
}

fn parse_line(line: &str) -> Option<LogRecord> {
    let line = line.trim();
    if line.is_empty() {
        return None;
    }
    serde_json::from_str(line).ok()
}

fn matches_filters(
    rec: &LogRecord,
    service: &Option<String>,
    status: &Option<i64>,
    start: &Option<String>,
    end: &Option<String>,
) -> bool {
    if let Some(s) = service {
        if rec.service != *s {
            return false;
        }
    }
    if let Some(st) = status {
        if rec.status != *st {
            return false;
        }
    }
    if let Some(s) = start {
        if rec.timestamp < *s {
            return false;
        }
    }
    if let Some(e) = end {
        if rec.timestamp > *e {
            return false;
        }
    }
    true
}

pub fn process_file(
    path: &Path,
    service: &Option<String>,
    status: &Option<i64>,
    start: &Option<String>,
    end: &Option<String>,
) -> AggregationState {
    let mut state = AggregationState::default();
    let file = match File::open(path) {
        Ok(f) => f,
        Err(_) => return state,
    };
    let reader = BufReader::new(file);
    for line in reader.lines() {
        let line = match line {
            Ok(l) => l,
            Err(_) => continue,
        };
        let rec = match parse_line(&line) {
            Some(r) => r,
            None => continue,
        };
        if !matches_filters(&rec, service, status, start, end) {
            continue;
        }
        state.add(&rec);
    }
    state
}

pub fn process_files_concurrent(
    paths: &[String],
    service: &Option<String>,
    status: &Option<i64>,
    start: &Option<String>,
    end: &Option<String>,
    max_workers: usize,
) -> AggregationState {
    let mut combined = AggregationState::default();
    if paths.is_empty() {
        return combined;
    }

    let results: Vec<AggregationState> = paths
        .par_iter()
        .map(|p| process_file(Path::new(p), service, status, start, end))
        .collect();

    for result in results {
        combined.merge(result);
    }
    combined
}
