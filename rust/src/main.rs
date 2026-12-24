mod engine;

use clap::Parser;
use engine::{
    process_file, process_files_concurrent, AggregationState,
};
use std::path::Path;

#[derive(Parser, Debug)]
#[command(author, version, about = "High-performance log processing engine (Rust)", long_about = None)]
struct Args {
    #[arg(required = true)]
    files: Vec<String>,

    #[arg(long)]
    service: Option<String>,

    #[arg(long)]
    status: Option<i64>,

    #[arg(long)]
    start: Option<String>,

    #[arg(long)]
    end: Option<String>,

    #[arg(long, default_value_t = 95.0)]
    percentile: f64,

    #[arg(long)]
    output: Option<String>,

    #[arg(long)]
    no_concurrent: bool,
}

fn main() {
    let args = Args::parse();

    let service = &args.service;
    let status = &args.status;
    let start = &args.start;
    let end = &args.end;

    let state: AggregationState = if args.no_concurrent || args.files.len() <= 1 {
        let mut combined = AggregationState::default();
        for f in &args.files {
            combined.merge(process_file(
                Path::new(f),
                service,
                status,
                start,
                end,
            ));
        }
        combined
    } else {
        process_files_concurrent(&args.files, service, status, start, end, 0)
    };

    let json = state.to_json(args.percentile);

    if let Some(output_path) = &args.output {
        let mut f = std::fs::File::create(output_path).expect("cannot create output file");
        use std::io::Write;
        f.write_all(json.as_bytes()).expect("cannot write output");
    } else {
        print!("{}", json);
    }
}
