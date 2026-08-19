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
"""Merge script to aggregate LiteRT-LM benchmark results and upload metrics to GCS.
"""

import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

DAWN_ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(DAWN_ROOT))

from testing.merge_scripts import merge_api


def find_gsutil() -> list[str]:
    gsutil_path = DAWN_ROOT / 'third_party' / 'depot_tools' / 'gsutil.py'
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


def generate_metadata(metadata_file_path: Path, timestamp: int, task_id: str,
                      build_properties_str: str | None) -> None:
    props = {}
    if build_properties_str:
        try:
            props = json.loads(build_properties_str)
            # Dump build properties to stdout for debugging purposes.
            print(
                f"Debugging - build_properties content:\n{json.dumps(props, indent=2)}"
            )
        except Exception as e:
            print(f"Warning: Failed to parse build-properties: {e}",
                  file=sys.stderr)

    # Try to extract the git revision from standard Chromium/LUCI build properties first.
    git_commit = props.get('git_revision') or props.get('got_revision')

    # Fallback to local git repository checked out on the coordinator VM.
    if not git_commit:
        try:
            res = subprocess.run(['git', 'rev-parse', 'HEAD'],
                                 cwd=DAWN_ROOT,
                                 capture_output=True,
                                 text=True,
                                 check=True)
            git_commit = res.stdout.strip()
        except Exception:
            git_commit = 'unknown'

    metadata = {
        'bot_id': os.environ.get('SWARMING_BOT_ID', 'none'),
        'task_id': task_id,
        'git_commit': git_commit,
        'timestamp': timestamp,
    }

    # Map standard Chromium build properties dynamically if present.
    for key, prop_name in {
            'builder_name': 'buildername',
            'build_number': 'buildnumber',
            'builder_group': 'builder_group',
    }.items():
        val = props.get(prop_name)
        if val is not None:
            metadata[key] = val

    with open(metadata_file_path, 'w', encoding='utf-8') as f:
        json.dump(metadata, f, indent=2)


def main() -> int:
    parser = merge_api.ArgumentParser()
    args = parser.parse_args()

    # Merge standard test result JSONs from all shards.
    merged_results = {
        'failures': [],
        'valid': True,
    }
    for json_file_str in args.jsons_to_merge:
        json_file = Path(json_file_str)
        if not json_file.exists():
            continue
        try:
            with open(json_file, 'r', encoding='utf-8') as f:
                results = json.load(f)
            if results.get('failures'):
                merged_results['failures'].extend(results['failures'])
            if not results.get('valid', True):
                merged_results['valid'] = False
        except Exception as e:
            print(f"Error reading {json_file}: {e}", file=sys.stderr)
            merged_results['valid'] = False

    # Write the combined results JSON required by the merge API.
    output_json_path = Path(args.output_json)
    with open(output_json_path, 'w', encoding='utf-8') as f:
        json.dump(merged_results, f, indent=2)

    # Locate litert_lm_metrics.pb from shard outputs.
    metric_files = []
    for json_file_str in args.jsons_to_merge:
        json_file = Path(json_file_str)
        isolated_outdir = json_file.parent
        pb_path = isolated_outdir / 'litert_lm_metrics.pb'
        if pb_path.exists():
            metric_files.append(pb_path)

    if not metric_files:
        print("Warning: No litert_lm_metrics.pb files found to upload.",
              file=sys.stderr)
        return 0

    # Upload metrics and generated metadata to GCS.
    timestamp = int(time.time())
    task_id = os.environ.get('BUILDBUCKET_BUILD_ID') or os.environ.get(
        'SWARMING_TASK_ID', 'local')
    run_id = f"{timestamp}_{task_id}"
    bucket_name = 'dawn-webgpu-perf-results'

    with tempfile.TemporaryDirectory() as tempdir_str:
        tempdir = Path(tempdir_str)
        # Generate metadata.json locally with accurate builder context.
        metadata_file = tempdir / 'metadata.json'
        generate_metadata(metadata_file, timestamp, task_id,
                          getattr(args, 'build_properties', None))

        # Dump metadata to STDOUT for temporary debugging purposes.
        with open(metadata_file, 'r', encoding='utf-8') as f:
            print(f"Debugging - metadata.json content:\n{f.read()}")

        upload_file_to_gcs(metadata_file, bucket_name,
                           f"{run_id}/metadata.json")

        # Upload found metric files.
        if len(metric_files) == 1:
            upload_file_to_gcs(metric_files[0], bucket_name,
                               f"{run_id}/litert_lm_metrics.pb")
        else:
            for i, pb_file in enumerate(metric_files):
                upload_file_to_gcs(pb_file, bucket_name,
                                   f"{run_id}/shard_{i}_litert_lm_metrics.pb")

    return 0


if __name__ == '__main__':
    sys.exit(main())
