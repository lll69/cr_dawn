#!/usr/bin/env python3
# Copyright 2026 The Dawn & Tint Authors
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions are met:
#
# 1. Redistributions of source code must retain the above copyright notice, this
#    list of conditions and the following disclaimer.
#
# 2. Redistributions in binary form must reproduce the above copyright notice,
#    this list of conditions and the following disclaimer in the documentation
#    and/or other materials provided with the distribution.
#
# 3. Neither the name of the copyright holder nor the names of its
#    contributors may be used to endorse or promote products derived from
#    this software without specific prior written permission.
#
# THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
# AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
# IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
# DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
# FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
# DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
# SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
# CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
# OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
# OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
"""Runs the LiteRT-LM performance tests.

This script acts as a thin wrapper around the litert_lm_advanced_main binary
to support running it on Swarming with correct libraries and paths.
"""

import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import time


def run_litert_lm(metric_proto_file_path: Path) -> subprocess.CompletedProcess:
    repo_root = Path(__file__).resolve().parent.parent
    binary_path = Path.cwd() / 'litert_lm_advanced_main'
    model_path = repo_root / 'third_party' / 'litert-lm' / 'data' / 'model.litertlm'

    cmd = [
        str(binary_path),
        '--benchmark',
        '--backend=gpu',
        f'--model_path={model_path}',
        f'--metric_proto_file_path={metric_proto_file_path}',
    ]

    print(f"Executing: {' '.join(cmd)}")

    # The .so files are isolated alongside the binary in the current build out directory,
    # so explicitly add them to the library path for execution on Linux bots.
    env = os.environ.copy()
    env['LD_LIBRARY_PATH'] = f"{Path.cwd()}{os.pathsep}{env.get('LD_LIBRARY_PATH', '')}"

    return subprocess.run(cmd, env=env, check=False)


def find_gsutil() -> list[str]:
    dawn_root = Path(__file__).resolve().parent.parent
    gsutil_path = dawn_root / 'third_party' / 'depot_tools' / 'gsutil.py'
    if not gsutil_path.exists():
        raise RuntimeError(f'Unable to find gsutil.py at {gsutil_path}')

    return [sys.executable, '-u', str(gsutil_path)]


def upload_file_to_gcs(local_file_path: Path, gcs_bucket: str,
                       gcs_dest_path: str) -> None:
    if not local_file_path.exists():
        raise FileNotFoundError(f"Local file not found at: {local_file_path}")

    gsutil_cmd = find_gsutil()
    gcs_url = f"gs://{gcs_bucket}/{gcs_dest_path}"

    cmd = gsutil_cmd + ['cp', str(local_file_path), gcs_url]
    print(f"Uploading {local_file_path.name} to GCS: {' '.join(cmd)}")
    subprocess.run(cmd, check=True)


def generate_metadata(metadata_file_path: Path, timestamp: int,
                      task_id: str) -> None:
    git_commit = 'unknown'
    repo_root = Path(__file__).resolve().parent.parent
    try:
        res = subprocess.run(['git', 'rev-parse', 'HEAD'],
                             cwd=repo_root,
                             capture_output=True,
                             text=True,
                             check=True)
        git_commit = res.stdout.strip()
    except Exception:
        pass

    metadata = {
        # LUCI/CI build context
        'builder_name': os.environ.get('BUILDBUCKET_BUILDER', 'none'),
        'build_number': os.environ.get('BUILDBUCKET_BUILD_NUMBER', 'none'),
        'bot_id': os.environ.get('SWARMING_BOT_ID', 'none'),
        'task_id': task_id,
        'buildbucket_id': os.environ.get('BUILDBUCKET_BUILD_ID', 'none'),

        # Source control context
        'git_commit': git_commit,
        'gerrit_change': os.environ.get('GERRIT_CHANGE_NUMBER', 'none'),
        'gerrit_patch_set': os.environ.get('GERRIT_PATCHSET_NUMBER', 'none'),

        # Runtime environment
        'timestamp': timestamp,
    }

    with open(metadata_file_path, 'w', encoding='utf-8') as f:
        json.dump(metadata, f, indent=2)


def generate_results_for_resultdb_ingestion(success: bool,
                                            output_file: str) -> None:
    generated_test_results = {
        'failures': [],
        'valid': True,
    }
    if not success:
        generated_test_results['failures'].append('litert_lm_advanced_main')

    with open(output_file, 'w', encoding='utf-8') as outfile:
        json.dump(generated_test_results, outfile)


def main() -> None:
    parser = argparse.ArgumentParser(description='Runs LiteRT-LM benchmarks')

    parser.add_argument('--isolated-script-test-output',
                        help='Path to the location to output JSON results.')
    parser.add_argument('--isolated-script-test-perf-output',
                        help='Currently unused, needed for bot support.')
    parser.add_argument('--isolated-script-test-launcher-retry-limit',
                        help='Currently unused, needed for bot support.')
    parser.add_argument('--isolated-script-test-repeat',
                        help='Currently unused, needed for bot support.')
    parser.add_argument('--isolated-script-test-filter',
                        help='Currently unused, needed for bot support.')
    args = parser.parse_args()

    metric_file = Path.cwd() / 'litert_lm_metrics.pb'
    if metric_file.exists():
        sys.exit(
            f"Error: {metric_file.name} already exists in the current working directory."
        )

    # Run the benchmark and generate metric files
    proc = run_litert_lm(metric_file)
    if args.isolated_script_test_output:
        generate_results_for_resultdb_ingestion(
            not proc.returncode, args.isolated_script_test_output)
    proc.check_returncode()

    # Determine GCS path details
    timestamp = int(time.time())
    task_id = os.environ.get('SWARMING_TASK_ID', 'local')

    run_id = f"{timestamp}_{task_id}"

    # Generate metadata file
    metadata_file = Path.cwd() / 'metadata.json'
    if metadata_file.exists():
        sys.exit(
            f"Error: {metadata_file.name} already exists in the current working directory."
        )
    generate_metadata(metadata_file, timestamp, task_id)

    # Upload files to GCS
    bucket_name = 'dawn-webgpu-perf-results'
    upload_file_to_gcs(metric_file, bucket_name,
                       f"{run_id}/litert_lm_metrics.pb")
    upload_file_to_gcs(metadata_file, bucket_name, f"{run_id}/metadata.json")


if __name__ == '__main__':
    main()
