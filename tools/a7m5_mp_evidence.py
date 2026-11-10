#!/usr/bin/env python3
"""Read-only, fail-closed MP log evidence checks for one caller-supplied run."""
import argparse
import io
import json
from pathlib import Path
import re
import struct

MAX_TEXT = 16 * 1024 * 1024
MAX_EVENTS = 64
MAX_LINE = 2048
AP_QUEUE = 0x831F09D0
LOCAL_QUEUE = 0x831F09D1
MP_SOURCE = 0x929009CF
MARKER = re.compile(r"(?<![A-Za-z0-9_])M5_(?:CP_MP|MP_)[A-Z_]*")
DECIMAL = re.compile(r"-?[0-9]{1,20}\Z")
HEX = re.compile(r"(?:0x)?[0-9a-fA-F]{1,8}\Z")
KEY = re.compile(r"[a-z_][a-z0-9_]{0,39}\Z")
PROVIDER_NUMBERS = (
    "seq tgid tid rc bytes published request_owner reply_owner internal_owner "
    "internal_alloc reply_alloc send internal_free request_free reply_free "
    "internal_size internal_enqueued direct_consumer preflight control control_readback "
    "registry_revision allocation_uncertain rollback"
).split()
QUEUE_FIELDS = {"queue_qid", "queue_rc", "queue_native_rc", "queue_valid", "queue_raw", "queue_words"}
PROVIDER_FIELDS = set(PROVIDER_NUMBERS) | QUEUE_FIELDS | {
    "qid", "source", "internal_source", "raw", "cp_state", "flag", "revision",
    "model_mask", "metadata", "request", "reply", "internal",
}
RECEIVE_FIELDS = set("n pid queue source size type captured raw before_original_dispatch".split())


def _decimal(value):
    if not DECIMAL.fullmatch(value):
        raise ValueError("invalid_integer")
    number = int(value, 10)
    if not -(1 << 31) <= number < (1 << 64):
        raise ValueError("integer_out_of_range")
    return number


def _hex(value):
    if not HEX.fullmatch(value):
        raise ValueError("invalid_hex_integer")
    return int(value, 16)


def _raw(value, size):
    if not re.fullmatch(r"[0-9a-fA-F]{%d}" % (size * 2), value):
        raise ValueError("raw_length_or_hex")
    return bytes.fromhex(value)


def _fields(text, allowed):
    fields = {}
    for token in text.split():
        key, equal, value = token.partition("=")
        if not equal or not KEY.fullmatch(key) or not value or len(value) > 160:
            raise ValueError("partial_or_invalid_fields")
        if key in fields:
            raise ValueError("duplicate_key")
        if key not in allowed:
            raise ValueError("unsupported_or_partial_field")
        fields[key] = value
    return fields


def _pair(value):
    parts = value.split("/")
    if len(parts) != 2:
        raise ValueError("invalid_pair")
    return [_decimal(part) for part in parts]


def _queue(fields):
    result = {"observed": False, "native_stat_rc": None, "guard_rc": None,
              "native_stat_ok": False, "guard_ok": False, "raw": None,
              "words": None, "qid": None, "generation_verified": False,
              "callback_identity_verified": False}
    if not QUEUE_FIELDS.intersection(fields):
        return result
    if not QUEUE_FIELDS.issubset(fields):
        raise ValueError("partial_queue_fields")
    stat = _decimal(fields["queue_native_rc"])
    guard = _decimal(fields["queue_rc"])
    valid = _decimal(fields["queue_valid"])
    qid = _hex(fields["queue_qid"])
    raw = _raw(fields["queue_raw"], 16)
    words = [_decimal(part) for part in fields["queue_words"].split("/")]
    if list(struct.unpack("<4I", raw)) != words or qid != AP_QUEUE or valid != int(stat == 0):
        raise ValueError("contradictory_queue_fields")
    queued, asynchronous, broadcast, synchronous = words
    shape_ok = asynchronous <= 1 and not broadcast and not synchronous and not (queued and asynchronous)
    expected_guard = stat if stat else (0 if shape_ok else -1018)
    if guard != expected_guard:
        raise ValueError("contradictory_queue_guard")
    result.update(observed=True, native_stat_rc=stat, guard_rc=guard,
                  native_stat_ok=stat == 0, guard_ok=guard == 0,
                  raw=raw.hex(), words=words, qid=qid)
    return result


def _provider(fields, result):
    out = result["fields"]
    for key in PROVIDER_NUMBERS:
        out[key] = _decimal(fields[key])
    for key in ("qid", "source", "internal_source", "model_mask"):
        out[key] = _hex(fields[key])
    for key in ("cp_state", "flag", "revision"):
        out[key] = _pair(fields[key])
    out["metadata"] = _decimal(fields["metadata"]) if "metadata" in fields else None
    result["queue_actual"] = _queue(fields)
    raw = _raw(fields["raw"], 8)
    framing = (out["seq"] > 0 and out["tgid"] > 0 and out["tid"] > 0 and
               out["qid"] == MP_SOURCE and out["source"] == LOCAL_QUEUE and
               out["bytes"] == 8 and raw == b"\0\0\0\0\x08\0\0\0")
    out["raw"] = raw.hex() if framing else None
    if not framing:
        result["reasons"].append("request_framing_or_identity")
    common = framing and out["allocation_uncertain"] == 0
    expected = {"rc": 0, "published": 1, "send": 0, "reply_owner": 3,
                "request_owner": 4, "internal_owner": 4, "internal_alloc": 0,
                "reply_alloc": 0, "internal_free": 0, "request_free": 0,
                "reply_free": 1, "rollback": 1}
    result["provider_published"] = common and all(out[key] == value for key, value in expected.items())
    queue = result["queue_actual"]
    if queue["observed"]:
        result["provider_published"] &= queue["native_stat_ok"] and queue["guard_ok"]
    control = {"direct_consumer": 1, "internal_enqueued": 0, "preflight": 0,
               "control": 0, "control_readback": 0, "internal_source": MP_SOURCE,
               "internal_size": 4}
    before, after = out["revision"]
    result["control_consumed"] = (common and all(out[key] == value for key, value in control.items()) and
        out["cp_state"] in ([1, 4], [4, 4]) and 0 < before < (1 << 64) - 1 and
        after == before + 1 and out["flag"] in ([0, 1], [1, 1]) and
        out["registry_revision"] >= 2 and out["model_mask"] == 0x1C80)
    if out["metadata"] not in (None, 0):
        result["provider_published"] = result["control_consumed"] = False
    if not result["provider_published"]:
        result["reasons"].append("provider_publish_or_native_cleanup_not_proven")
    if not result["control_consumed"]:
        result["reasons"].append("control_execution_or_revision_not_proven")
    if ((out["published"] == 1) != (out["send"] == 0) or
        (out["published"] == 1 and (out["reply_owner"] != 3 or out["reply_free"] != 1 or out["rollback"] != 1)) or
        (out["rc"] == 0 and not (result["provider_published"] and result["control_consumed"]))):
        raise ValueError("contradictory_success_or_publication")


def _snapshot(raw):
    if struct.unpack_from("<2I", raw) != (1, 55):
        raise ValueError("snapshot_header")
    sizes = {7: 8, 10: 2, 11: 4, 12: 1}
    at, records, seen = 8, [], set()
    while at < len(raw):
        if at + 8 > len(raw):
            raise ValueError("snapshot_truncated_record_header")
        model, size = struct.unpack_from("<2I", raw, at)
        if model in seen:
            raise ValueError("snapshot_duplicate_id")
        if model not in sizes:
            raise ValueError("snapshot_unknown_id")
        if size != sizes[model]:
            raise ValueError("snapshot_bad_record_size")
        if at + 8 + size > len(raw):
            raise ValueError("snapshot_record_out_of_bounds")
        seen.add(model)
        records.append({"id": model, "size": size, "raw": raw[at + 8:at + 8 + size].hex()})
        at += 8 + size
    if [record["id"] for record in records] != list(sizes):
        raise ValueError("snapshot_record_order_or_missing")
    return records


def _receive(fields, result):
    out = result["fields"]
    for key in ("n", "pid", "size", "type", "captured", "before_original_dispatch"):
        out[key] = _decimal(fields[key])
    for key in ("queue", "source"):
        out[key] = _hex(fields[key])
    if not 0 <= out["n"] < 16 or out["pid"] <= 0 or out["before_original_dispatch"] != 1:
        raise ValueError("receive_identity_ticket_or_dispatch_marker")
    if out["queue"] == AP_QUEUE:
        result["kind"] = "snapshot"
        if out["source"] != MP_SOURCE or (out["size"], out["captured"], out["type"]) != (55, 55, 1):
            raise ValueError("snapshot_route_size_capture_or_type")
        raw = _raw(fields["raw"], 55)
        result["records"] = _snapshot(raw)
    elif out["queue"] == LOCAL_QUEUE:
        if out["source"] != AP_QUEUE or (out["size"], out["captured"]) != (4, 4):
            raise ValueError("local_route_size_or_capture")
        raw = _raw(fields["raw"], 4)
        if out["type"] not in (4, 11, 12) or struct.unpack("<I", raw)[0] != out["type"]:
            raise ValueError("local_type_or_raw")
        result["kind"] = "local4" if out["type"] == 4 else "timer_raw_event"
    else:
        raise ValueError("unsupported_receive_queue")
    out["raw"] = raw.hex()
    result["framing_valid"] = True


def analyze(text):
    """Return bounded JSON-safe evidence; never open files or execute source/guest code.

    shortcut: one request/snapshot/local4 per supplied run; add a source-backed
    transaction identity before correlating retries or interleaved snapshots.
    """
    result = {"schema": "a7m5-mp-log-evidence-v1", "status": "incomplete", "ambiguous": False,
              "provider_published": False, "control_consumed": False, "original_receive": False,
              "ap_own_local4": False, "own_completion_observed": False,
              "evidence_error_observed": False, "home_verified": False, "lcd_verified": False,
              "timer_lifecycle_verified": False, "timer_irq_verified": False, "timer_free_verified": False,
              "run_identity_verified": False, "requests": [], "receives": [], "reasons": [],
              "limits": {"max_text_chars": MAX_TEXT, "max_events": MAX_EVENTS,
                         "max_marker_line_chars": MAX_LINE, "requests_per_run": 1,
                         "snapshots_per_run": 1, "local4_per_run": 1,
                         "run_binding": "caller_supplied_single_run_text"}}
    reasons = result["reasons"]
    if not isinstance(text, str) or len(text) > MAX_TEXT:
        reasons.append("input_type_or_size_limit")
        result["status"] = "rejected"
        return result
    fatal = False
    events = 0
    for line_number, line in enumerate(io.StringIO(text), 1):
        match = MARKER.search(line)
        if match is None:
            continue
        marker = match.group()
        if marker == "M5_MP_RESOURCE" and MARKER.search(line, match.end()) is None:
            continue
        if events >= MAX_EVENTS:
            reasons.append("event_limit")
            fatal = True
            break
        events += 1
        row = {"line": line_number, "fields": {}, "reasons": []}
        provider = marker == "M5_CP_MP_REQUEST"
        receiver = marker == "M5_MP_RECV"
        if provider:
            row.update(provider_published=False, control_consumed=False, native_rc_observations=[])
            result["requests"].append(row)
        elif receiver:
            row.update(kind="unknown", framing_valid=False)
            result["receives"].append(row)
        try:
            if len(line) > MAX_LINE:
                raise ValueError("marker_line_limit")
            if provider:
                row["native_rc_observations"] = [_decimal(value) for value in re.findall(
                    r"(?<!\S)rc=(-?[0-9]{1,11})(?=\s|$)", line[match.end():])][:MAX_EVENTS]
            if MARKER.search(line, match.end()) is not None:
                raise ValueError("interleaved_markers")
            if not line.endswith("\n"):
                raise ValueError("unterminated_marker_line")
            if not provider and not receiver:
                raise ValueError("partial_or_unsupported_marker")
            if not line[match.end():match.end() + 1].isspace():
                raise ValueError("partial_or_invalid_marker_boundary")
            fields = _fields(line[match.end():], PROVIDER_FIELDS if provider else RECEIVE_FIELDS)
            if provider:
                _provider(fields, row)
            else:
                _receive(fields, row)
        except (KeyError, ValueError) as error:
            reason = "missing_required_field" if isinstance(error, KeyError) else str(error)
            row["reasons"].append(reason)
            reasons.append(reason)
            fatal = True
            if reason.startswith("contradictory") or reason in ("duplicate_key", "interleaved_markers"):
                result["ambiguous"] = True
    requests, receives = result["requests"], result["receives"]
    if not requests:
        reasons.append("missing_provider_request")
    if len(requests) > 1:
        reasons.append("multiple_requests_or_retries_unsupported")
        result["ambiguous"] = True
    owners = {row["fields"]["tgid"] for row in requests if "tgid" in row["fields"]}
    if len(owners) > 1:
        reasons.append("multiple_run_owners")
        result["ambiguous"] = True
    owner = next(iter(owners)) if len(owners) == 1 else None
    snapshots = [row for row in receives if row.get("kind") == "snapshot"]
    local4 = [row for row in receives if row.get("kind") == "local4"]
    if len(snapshots) > 1 or len(local4) > 1:
        reasons.append("multiple_receive_candidates")
        result["ambiguous"] = True
    tickets = [(row["fields"].get("pid"), row["fields"].get("n")) for row in receives]
    if len(tickets) != len(set(tickets)):
        reasons.append("duplicate_receive_ticket")
        result["ambiguous"] = True
    if owner is not None and any(row["fields"].get("pid") != owner for row in receives):
        reasons.append("pid_tgid_mismatch")
        result["ambiguous"] = True
    if snapshots and len(requests) == 1 and requests[0]["fields"].get("published") == 0:
        reasons.append("receive_contradicts_unpublished_request")
        result["ambiguous"] = True
    for row in requests:
        result["evidence_error_observed"] |= (any(value < 0 for value in row["native_rc_observations"]) or any(
            isinstance(value, int) and value < 0 for value in row["fields"].values()))
        reasons.extend(row["reasons"])
    if not snapshots:
        reasons.append("missing_original_snapshot_receive")
    if not local4:
        reasons.append("missing_ap_local4")
    ordered = (len(snapshots) == len(local4) == 1 and snapshots[0]["line"] < local4[0]["line"] and
               snapshots[0]["fields"]["n"] < local4[0]["fields"]["n"])
    if local4 and snapshots and not ordered:
        reasons.append("local4_not_after_snapshot")
    usable = not fatal and not result["ambiguous"] and len(requests) == 1 and owner is not None
    if usable:
        result["provider_published"] = requests[0]["provider_published"]
        result["control_consumed"] = requests[0]["control_consumed"]
        result["original_receive"] = len(snapshots) == 1 and snapshots[0]["framing_valid"]
        result["ap_own_local4"] = bool(result["original_receive"] and ordered and local4[0]["framing_valid"])
        result["own_completion_observed"] = all(result[key] for key in (
            "provider_published", "control_consumed", "original_receive", "ap_own_local4"))
    result["reasons"] = list(dict.fromkeys(reasons))[:MAX_EVENTS]
    if result["ambiguous"]:
        result["status"] = "ambiguous"
    elif fatal or result["evidence_error_observed"]:
        result["status"] = "rejected"
    elif result["own_completion_observed"]:
        result["status"] = "own_completion_observed"
    return result


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("console", type=Path, help="one run's console text (explicit path required)")
    parser.add_argument("--output", type=Path, required=True, help="new structured JSON file; never overwrite")
    args = parser.parse_args(argv)
    try:
        with args.console.open(encoding="utf-8", errors="replace") as source:
            result = analyze(source.read(MAX_TEXT + 1))
        with args.output.open("x", encoding="utf-8") as output:
            json.dump(result, output, indent=2, sort_keys=True)
            output.write("\n")
    except OSError:
        parser.exit(2, "MP_EVIDENCE_ERROR: cannot read console or create new output file\n")
    print(json.dumps({key: result[key] for key in (
        "status", "provider_published", "control_consumed", "original_receive", "own_completion_observed")}, sort_keys=True))
    return 0 if result["own_completion_observed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
