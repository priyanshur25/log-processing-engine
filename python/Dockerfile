FROM python:3.11-slim

WORKDIR /app
COPY python/src/ ./src/

# No external dependencies required

ENTRYPOINT ["python3", "src/cli.py"]
