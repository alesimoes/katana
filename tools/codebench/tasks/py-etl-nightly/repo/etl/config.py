"""Job settings. Can be overridden with ETL_* environment variables."""
import os

INPUT_GLOB = os.environ.get("ETL_INPUT_GLOB", "*.csv")
OUTPUT_HEADER = ["hour_utc", "device", "count", "total"]
MAX_BAD_RATIO = float(os.environ.get("ETL_MAX_BAD_RATIO", "0.0"))     # 0: any bad record aborts the job
VALUE_DECIMALS = 3
