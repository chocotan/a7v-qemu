#!/usr/bin/env python3
"""A7M5 partition import, provenance status, and original-kernel bring-up."""
import argparse
import json
import math
import os
from pathlib import Path
import sys
import time

from a7m5_assets import FIRMWARE, ROOT, prepare, verify_prepared


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='action', required=True)
    imp = sub.add_parser('prepare', help='decrypt the official firmware and assemble an isolated RAM root')
    imp.add_argument('--firmware', type=Path, default=FIRMWARE)
    sub.add_parser('status', help='verify prepared boot assets and show capability status')
    boot = sub.add_parser('boot', help='boot the original 5.15 kernel and run shell commands')
    boot.add_argument('--app', action='store_true', help='use the existing app hardware/resource DT profile with the root shell')
    boot.add_argument('--command', action='append', default=[])
    boot.add_argument('--timeout', type=float, default=60)
    args = parser.parse_args()
    if args.action == 'boot' and (not math.isfinite(args.timeout) or args.timeout <= 0):
        parser.error('--timeout must be finite and positive')
    if args.action == 'boot' and any(not command.isascii() for command in args.command):
        parser.error('--command must contain ASCII text')
    if args.action == 'prepare':
        print(json.dumps(prepare(args.firmware), indent=2))
        return 0
    if args.action == 'status':
        data = verify_prepared()
        data['acceptance'] = json.loads((ROOT / 'validation/status.json').read_text())
        print(json.dumps(data, indent=2, ensure_ascii=False))
        return 0
    from a7m5_vm import Guest
    run_dir = ROOT / 'runtime/runs' / (time.strftime('%Y%m%d-%H%M%S') + '-' + str(time.time_ns() % 1000000))
    print('EVIDENCE=' + str(run_dir), flush=True)
    guest = Guest(run_dir, app=args.app, minimal_sd=bool(os.environ.get('A7M5_SD_IMAGE')))
    result = {'guest_ready': False, 'commands': [], 'original_ap_verified': False,
              'original_lcd_verified': False, 'capture_verified': False}
    rc = 1
    try:
        guest.wait_ready(args.timeout)
        result['guest_ready'] = True
        for command in args.command or ['uname -a; grep -E \'^(Uid|Gid):\' /proc/$$/status; cat /version.txt']:
            output, status = guest.run(command, args.timeout)
            sys.stdout.write(output.decode('utf-8', 'replace'))
            result['commands'].append({'command': command, 'returncode': status})
            if status:
                raise RuntimeError('guest command failed: rc=' + str(status))
        rc = 0
    except (RuntimeError, TimeoutError) as error:
        result['error'] = str(error)
        print(str(error), file=sys.stderr, flush=True)
        try:
            guest.diagnose()
        except (RuntimeError, OSError) as diagnostic_error:
            result['diagnostic_error'] = str(diagnostic_error)
    finally:
        try:
            guest.close()
        except (RuntimeError, OSError) as error:
            rc = 1
            result['shutdown_error'] = str(error)
            print(str(error), file=sys.stderr, flush=True)
        finally:
            (run_dir / 'result.json').write_text(json.dumps(result, indent=2) + '\n')
    return rc


if __name__ == '__main__':
    try:
        raise SystemExit(main())
    except (ValueError, RuntimeError, OSError) as error:
        print('A7M5_ERROR: ' + str(error), file=sys.stderr)
        raise SystemExit(1)
