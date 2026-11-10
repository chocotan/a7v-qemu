"""MP evidence is a bounded log check, with independent stage accounting."""
import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import sys

import pytest

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("a7m5_mp_evidence", ROOT / "tools/a7m5_mp_evidence.py")
mp = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(mp)

PROVIDER = (
    "[ 1.0] M5_CP_MP_REQUEST seq=1 qid=0x929009cf source=0x831f09d1 "
    "request=0000000000000001 reply=0000000000000002 internal=0000000000000003 "
    "bytes=8 raw=0000000008000000 tgid=413 tid=489 rc=0 published=1 "
    "request_owner=4 reply_owner=3 internal_owner=4 internal_alloc=0 reply_alloc=0 send=0 "
    "internal_free=0 request_free=0 reply_free=1 internal_source=0x929009cf internal_size=4 "
    "internal_enqueued=0 direct_consumer=1 metadata=0 preflight=0 control=0 control_readback=0 "
    "cp_state=1/4 flag=0/1 revision=1/2 registry_revision=2 model_mask=0x1c80 "
    "allocation_uncertain=0 rollback=1 queue_qid=0x831f09d0 queue_rc=0 queue_native_rc=0 "
    "queue_valid=1 queue_raw=00000000010000000000000000000000 queue_words=0/1/0/0\n"
)


def snapshot_body():
    return (struct.pack("<2I", 1, 55) + struct.pack("<2I", 7, 8) + bytes.fromhex("ffffffff00000000") +
            struct.pack("<2I", 10, 2) + b"\0\0" + struct.pack("<2I", 11, 4) + b"\0" * 4 +
            struct.pack("<2I", 12, 1) + b"\0")


def snapshot(body=None, **changes):
    fields = dict(n=0, pid=413, queue="831f09d0", source="929009cf", size=55, type=1,
                  captured=55, raw=(snapshot_body() if body is None else body).hex(), before_original_dispatch=1)
    fields.update(changes)
    return "M5_MP_RECV " + " ".join(f"{key}={value}" for key, value in fields.items()) + "\n"


def local(kind=4, **changes):
    fields = dict(n=1, pid=413, queue="831f09d1", source="831f09d0", size=4, type=kind,
                  captured=4, raw=struct.pack("<I", kind).hex(), before_original_dispatch=1)
    fields.update(changes)
    return "M5_MP_RECV " + " ".join(f"{key}={value}" for key, value in fields.items()) + "\n"


def change_provider(**changes):
    tokens = PROVIDER.rstrip().split()
    for key, value in changes.items():
        tokens = [f"{key}={value}" if token.startswith(key + "=") else token for token in tokens]
    return " ".join(tokens) + "\n"


def positive():
    return PROVIDER + snapshot() + local()


def test_small_positive_and_separate_stages():
    result = mp.analyze(positive())
    assert result["status"] == "own_completion_observed"
    assert all(result[key] for key in ("provider_published", "control_consumed", "original_receive",
                                       "ap_own_local4", "own_completion_observed"))
    assert result["requests"][0]["fields"]["reply_free"] == 1
    queue = result["requests"][0]["queue_actual"]
    assert queue["native_stat_ok"] and queue["guard_ok"]
    assert not queue["generation_verified"] and not queue["callback_identity_verified"]
    assert [(r["id"], r["size"]) for r in result["receives"][0]["records"]] == [(7, 8), (10, 2), (11, 4), (12, 1)]
    assert not any(result[key] for key in ("home_verified", "lcd_verified", "timer_lifecycle_verified",
                                          "timer_irq_verified", "timer_free_verified", "run_identity_verified"))
    assert not mp.analyze(PROVIDER)["original_receive"]
    received = mp.analyze(PROVIDER + snapshot())
    assert received["original_receive"] and not received["own_completion_observed"]
    assert mp.analyze(change_provider(cp_state="4/4", flag="1/1", revision="2/3") + snapshot() + local())["control_consumed"]


def test_resource_diagnostics_are_not_receive_or_provider_evidence():
    resource = "M5_MP_RESOURCE private_path=/private/asset bytes=999\n"
    result = mp.analyze(resource * 100 + positive() + resource)
    assert result["own_completion_observed"] and not result["reasons"]
    assert len(result["requests"]) == 1 and len(result["receives"]) == 2
    assert "private_path" not in json.dumps(result)
    mixed = mp.analyze(positive() + resource.rstrip() + " " + local())
    assert "interleaved_markers" in mixed["reasons"] and not mixed["own_completion_observed"]


def test_v43_real_negative_preserves_original_failure():
    console = ROOT / "runtime/runs/ap-batch-v43-20261107-165914/console.log"
    if not console.exists():
        pytest.skip("private local v43 console is not distributed")
    result = mp.analyze(console.read_text(encoding="utf-8", errors="replace"))
    assert result["status"] == "rejected" and result["evidence_error_observed"]
    assert len(result["requests"]) == 1
    fields = result["requests"][0]["fields"]
    assert fields["rc"] == -1018 and fields["published"] == 0 and fields["send"] == 1
    assert fields["control"] == fields["control_readback"] == fields["request_free"] == 1
    assert not result["requests"][0]["queue_actual"]["observed"]
    assert "partial_or_unsupported_marker" not in result["reasons"]
    assert all(result[key] is False for key in (
        "provider_published", "control_consumed", "original_receive", "own_completion_observed"))


@pytest.mark.parametrize("field", ["internal_alloc", "reply_alloc", "send", "internal_free", "request_free",
                                   "metadata", "preflight", "control", "control_readback"])
def test_not_called_one_is_never_success(field):
    result = mp.analyze(change_provider(**{field: 1}) + snapshot() + local())
    assert result["requests"][0]["fields"][field] == 1
    assert not result["own_completion_observed"]
    if field in ("preflight", "control", "control_readback"):
        assert not result["control_consumed"]
    else:
        assert not result["provider_published"]


@pytest.mark.parametrize("changes", [dict(reply_owner=4), dict(request_owner=1), dict(internal_owner=2),
    dict(reply_free=0), dict(allocation_uncertain=1), dict(rc=-77), dict(bytes=9), dict(qid="0x929009cd"),
    dict(raw="0000000009000000")])
def test_provider_rejects_bad_ownership_cleanup_or_framing(changes):
    assert not mp.analyze(change_provider(**changes) + snapshot() + local())["provider_published"]


@pytest.mark.parametrize("changes", [dict(revision="1/1"), dict(revision="1/3"), dict(revision="0/1"),
    dict(revision="18446744073709551615/0"), dict(cp_state="1/1"), dict(cp_state="2/4"),
    dict(internal_enqueued=1), dict(direct_consumer=0), dict(flag="0/0"), dict(internal_size=3),
    dict(internal_source="0x929009cd"), dict(model_mask="0x1c00")])
def test_control_requires_real_consume_readback_and_single_revision_increment(changes):
    result = mp.analyze(change_provider(**changes) + snapshot() + local())
    assert not result["control_consumed"] and not result["own_completion_observed"]


@pytest.mark.parametrize("changes", [dict(size=54), dict(captured=54), dict(type=2), dict(source="929009cd"),
    dict(queue="831f09d2"), dict(before_original_dispatch=0), dict(raw=snapshot_body().hex()[:-2]),
    dict(raw=snapshot_body().hex() + "00"), dict(raw="z" * 110)])
def test_bad_snapshot_size_capture_type_route_or_hex(changes):
    result = mp.analyze(PROVIDER + snapshot(**changes) + local())
    assert result["status"] == "rejected" and not result["original_receive"]
    assert not result["own_completion_observed"]
    assert "raw" not in result["receives"][0]["fields"]


@pytest.mark.parametrize("offset,value,reason", [(4, 54, "snapshot_header"),
    (24, 9, "snapshot_unknown_id"), (24, 7, "snapshot_duplicate_id"),
    (28, 3, "snapshot_bad_record_size"), (46, 10, "snapshot_duplicate_id"),
    (50, 4096, "snapshot_bad_record_size")])
def test_bad_record_headers(offset, value, reason):
    raw = bytearray(snapshot_body())
    struct.pack_into("<I", raw, offset, value)
    result = mp.analyze(PROVIDER + snapshot(raw) + local())
    assert reason in result["reasons"] and not result["original_receive"]


def test_truncated_record_bytes_and_overflow_size():
    for cut in range(55):
        result = mp.analyze(PROVIDER + snapshot(snapshot_body()[:cut]) + local())
        expected = "partial_or_invalid_fields" if cut == 0 else "raw_length_or_hex"
        assert expected in result["reasons"]
        assert not result["original_receive"] and not result["own_completion_observed"]
    raw = bytearray(snapshot_body())
    struct.pack_into("<I", raw, 50, 0xFFFFFFFF)
    result = mp.analyze(PROVIDER + snapshot(raw) + local())
    assert "snapshot_bad_record_size" in result["reasons"]
    assert not result["own_completion_observed"]


def test_valid_sizes_with_wrong_record_order_are_rejected():
    raw = snapshot_body()
    reordered = raw[:8] + raw[24:34] + raw[8:24] + raw[34:]
    result = mp.analyze(PROVIDER + snapshot(reordered) + local())
    assert "snapshot_record_order_or_missing" in result["reasons"]
    assert not result["original_receive"]


def test_internally_contradictory_success_records_are_ambiguous():
    for changes in (dict(send=1), dict(published=0), dict(control=1), dict(request_free=1), dict(reply_free=0)):
        result = mp.analyze(change_provider(**changes))
        assert result["status"] == "ambiguous" and not result["own_completion_observed"]
        assert "contradictory_success_or_publication" in result["reasons"]


def test_pid_owner_binding_and_unknown_owner():
    for text in (PROVIDER + snapshot(pid=414) + local(pid=414), PROVIDER + snapshot() + local(pid=414)):
        result = mp.analyze(text)
        assert result["ambiguous"] and "pid_tgid_mismatch" in result["reasons"]
        assert not result["original_receive"] and not result["own_completion_observed"]
    assert not mp.analyze(snapshot() + local())["original_receive"]


def test_local4_must_follow_receive_with_later_ticket():
    for text in (PROVIDER + local() + snapshot(), PROVIDER + snapshot(n=2) + local(n=1)):
        result = mp.analyze(text)
        assert result["original_receive"] and not result["ap_own_local4"]
        assert not result["own_completion_observed"]
        assert "local4_not_after_snapshot" in result["reasons"]


@pytest.mark.parametrize("changes", [dict(raw="03000000"), dict(type=3), dict(source="929009cf"),
                                     dict(size=8), dict(captured=3)])
def test_bad_local4_never_completes(changes):
    assert not mp.analyze(PROVIDER + snapshot() + local(**changes))["own_completion_observed"]


def test_cross_thread_provider_print_may_follow_receive_and_completion():
    result = mp.analyze(snapshot() + local() + PROVIDER)
    assert result["own_completion_observed"]
    assert result["requests"][0]["fields"]["tid"] != result["receives"][0]["fields"]["pid"]


@pytest.mark.parametrize("extra", [PROVIDER, snapshot(), local(),
    change_provider(seq=2, cp_state="4/4", flag="1/1", revision="2/3"), change_provider(tgid=414)])
def test_duplicates_retries_and_multiple_candidates_are_ambiguous(extra):
    result = mp.analyze(positive() + extra)
    assert result["ambiguous"] and result["status"] == "ambiguous"
    assert not result["own_completion_observed"]


def test_error_record_cannot_be_backfilled_by_later_success():
    first = change_provider(rc=-1018, published=0, request_owner=1, reply_owner=4, send=1,
        request_free=1, reply_free=0, control=1, control_readback=1, direct_consumer=0,
        cp_state="1/1", flag="0/0", revision="1/1", rollback=0)
    result = mp.analyze(first + positive())
    assert result["ambiguous"] and result["evidence_error_observed"]
    assert result["requests"][0]["fields"]["rc"] == -1018
    assert not result["requests"][0]["provider_published"]
    assert result["requests"][1]["provider_published"]
    assert not result["own_completion_observed"]
    assert mp.analyze(first + snapshot() + local())["ambiguous"]


@pytest.mark.parametrize("line", ["M5_MP_RECV\n", "M5_MP_RE\n", "M5_CP_MP_REQ\n",
    "M5_MP_RECVn=0\n", "M5_CP_MP_REQUEST seq=1 rc=-1018\n", local().rstrip(), local().rstrip() + " partial=1\n",
    local().rstrip() + " truncated=1\n", PROVIDER.rstrip() + " rc=-1018\n",
    snapshot().rstrip() + " before_original_dispatch=0\n", local().rstrip() + local()])
def test_partial_or_contradictory_markers_poison_summary(line):
    result = mp.analyze(positive() + line)
    assert result["status"] in ("ambiguous", "rejected")
    assert not result["own_completion_observed"]


def test_conflicting_duplicate_rc_and_partial_error_remain_visible():
    for line in (PROVIDER.rstrip() + " rc=-1018\n", "M5_CP_MP_REQUEST seq=1 rc=-1018\n"):
        result = mp.analyze(line)
        assert result["evidence_error_observed"]
        assert -1018 in result["requests"][0]["native_rc_observations"]
        assert not result["own_completion_observed"]


def test_queue_raw_and_native_guard_errors_stay_distinct():
    rejected = change_provider(rc=-1018, published=0, request_owner=1, reply_owner=4, send=1,
        request_free=1, reply_free=0, direct_consumer=0, control=1, control_readback=1,
        cp_state="1/1", flag="0/0", revision="1/1", rollback=0, queue_rc=-1018,
        queue_raw="00000000020000000000000000000000", queue_words="0/2/0/0")
    result = mp.analyze(rejected)
    queue = result["requests"][0]["queue_actual"]
    assert queue["native_stat_ok"] and not queue["guard_ok"] and queue["guard_rc"] == -1018
    assert not result["provider_published"]
    assert mp.analyze(change_provider(queue_words="0/2/0/0"))["status"] == "ambiguous"
    assert mp.analyze(change_provider(queue_native_rc=1, queue_valid=0, queue_rc=1))["requests"][0]["queue_actual"]["native_stat_ok"] is False
    partial = PROVIDER.replace(" queue_words=0/1/0/0", "")
    assert "partial_queue_fields" in mp.analyze(partial)["reasons"]
    assert mp.analyze(change_provider(queue_valid=0))["status"] == "ambiguous"


def test_raw_timer_events_do_not_prove_lifecycle_irq_or_free():
    result = mp.analyze(positive() + local(11, n=2) + local(12, n=3))
    timers = [row for row in result["receives"] if row["kind"] == "timer_raw_event"]
    assert [row["fields"]["raw"] for row in timers] == ["0b000000", "0c000000"]
    assert result["own_completion_observed"]
    assert not any(result[key] for key in ("timer_lifecycle_verified", "timer_irq_verified", "timer_free_verified"))


def test_bounds_and_no_arbitrary_text_or_pointers_in_output():
    assert mp.analyze("x" * (mp.MAX_TEXT + 1))["status"] == "rejected"
    assert mp.analyze(None)["status"] == "rejected"
    result = mp.analyze(positive() + local() * (mp.MAX_EVENTS + 2))
    assert len(result["requests"]) + len(result["receives"]) <= mp.MAX_EVENTS
    assert len(result["reasons"]) <= mp.MAX_EVENTS and "event_limit" in result["reasons"]
    assert not result["own_completion_observed"]
    text = json.dumps(mp.analyze("private unrelated data\n" + positive()))
    assert "private unrelated data" not in text
    assert '"request":' not in text and '"reply":' not in text and '"internal":' not in text
    overlong = "M5_MP_RECV " + "x" * mp.MAX_LINE + "\n"
    assert "marker_line_limit" in mp.analyze(positive() + overlong)["reasons"]


def test_cli_explicit_paths_exclusive_output_and_negative_exit(tmp_path):
    source, output = tmp_path / "console.log", tmp_path / "evidence.json"
    source.write_text("private unrelated data\n" + positive())
    command = [sys.executable, str(ROOT / "tools/a7m5_mp_evidence.py"), str(source), "--output", str(output)]
    run = subprocess.run(command, capture_output=True, text=True, timeout=5)
    assert run.returncode == 0 and json.loads(output.read_text())["own_completion_observed"]
    assert "private unrelated data" not in output.read_text() + run.stdout + run.stderr
    original = output.read_bytes()
    assert subprocess.run(command, capture_output=True, timeout=5).returncode == 2
    assert output.read_bytes() == original
    source.write_text(PROVIDER)
    output.unlink()
    assert subprocess.run(command, capture_output=True, timeout=5).returncode == 1
    assert not json.loads(output.read_text())["own_completion_observed"]
    assert subprocess.run([sys.executable, str(ROOT / "tools/a7m5_mp_evidence.py")],
                          capture_output=True, timeout=5).returncode == 2
