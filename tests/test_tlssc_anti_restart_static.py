"""Static integration checks for the imported unlock-more TLSSC replay engine."""

from pathlib import Path
import gzip
import re


ROOT = Path(__file__).resolve().parents[1]


def read(relative: str) -> str:
    return (ROOT / relative).read_text(encoding="utf-8")


def main() -> None:
    eap = read("eap_anti_restart.h")
    runtime = read("can_runtime.h")
    sketches = sorted(ROOT.glob("*.ino"))
    assert len(sketches) == 1, sketches
    ino = sketches[0].read_text(encoding="utf-8")
    web = read("web_api.h")
    core = read("p4can_core_state.h")
    transport = read("p4_can.h")
    lighting = read("lighting/lighting_runtime.h")

    for marker in (
        "FEIFAN_EAP_NR_REBOOTFIX",
        "FEIFAN_EAP_NR_WAKE_GAP_MS",
        "FEIFAN_EAP_NR_MAX_FRAMES",
        "feifanEapNrLoad",
        "feifanEapNrTick",
        "feifanEapNrConfigJson",
        "eapNrSetEnabled",
        "eapHex",
    ):
        assert marker in eap, marker

    # The universal build uses its Service-mode Restore setting as the explicit
    # prerequisite and must not reference the removed unlock-more globals.
    assert "eapNrRestorePrereq" in eap
    assert "chinaRestoreEnabled" in eap
    assert "bannedCar" not in eap
    assert "tlsscRestoreEnabled" not in eap
    assert "fsdHideGradeRaw" not in eap

    assert runtime.count("eapNrObserve331(") == 3
    assert runtime.count("eapNrTick();") == 1
    assert "feifanEapNrNoteGearStalk" in runtime
    assert '#include "eap_anti_restart.h"' in ino
    assert "serviceSettingsLoad();\n  eapNrLoad();" in ino

    assert 'server.on("/api/service-mode/anti-restart",HTTP_POST,httpServiceSettingsAntiRestart);' in web
    assert "eapNrSetEnabled(enabled)" in web
    assert "eapNrStatsAppend(jw);" in web
    assert "eapNrPersistFrame();" in web

    assert "FEIFAN_EAP_NR_TX_MASK" in core
    assert "eapNrPriorityHold" in lighting
    assert "P4_CAN_TX_SOURCE_TLSSC_ANTI_RESTART" in transport
    assert "p4CanAntiRestartParkBypass" in transport
    assert "p4CanSendB(&out, 0, P4_CAN_TX_SOURCE_TLSSC_ANTI_RESTART)" in eap
    assert "p4CanParkTxBlocked()&&!antiRestart" in transport
    assert "antiRestart && p4CanParkTxBlocked()" in transport
    assert "p4_twai_transmit_restore_now_v2(p4CanHandles[bus], f)" in transport

    dashboard_files = (
        "dashboard_source.html",
        "zh-CN/dashboard_source.zh-CN.html",
        "zh-TW/dashboard_source.zh-TW.html",
        "dashboard_demo.html",
        "zh-CN/dashboard_demo.zh-CN.html",
        "zh-TW/dashboard_demo.zh-TW.html",
        "index_html.h",
        "index_html_zh.h",
        "index_html_tw.h",
    )
    for relative in dashboard_files:
        dashboard = read(relative)
        if relative.startswith("index_html"):
            encoded = bytes(int(value, 16) for value in re.findall(r"0x([0-9A-Fa-f]{2})", dashboard))
            dashboard = gzip.decompress(encoded).decode("utf-8")
        assert 'id="eapNrToggle"' in dashboard, relative
        assert "/api/service-mode/anti-restart" in dashboard, relative
        assert "eapNrStatus" in dashboard, relative
        if relative.endswith(".html"):
            assert dashboard.count("$('serviceEnter').onclick=()=>changeServiceSettings(true);") == 1, relative

    print("PASS TLSSC anti-restart static integration: unlock-more engine, Service mode API/UI, CAN routes and embedded dashboards")


if __name__ == "__main__":
    main()
