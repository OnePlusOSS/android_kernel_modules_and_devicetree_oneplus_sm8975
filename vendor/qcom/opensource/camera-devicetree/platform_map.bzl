load("@bazel_skylib//lib:sets.bzl", "sets")

_platform_map = {
    "alor": {
        "dtbo_list": [
            # keep sorted
            {"name": "alor-camera-sensor-cdp.dtbo"},
            {"name": "alor-camera-sensor-mtp-peach.dtbo"},
            {"name": "alor-camera-sensor-mtp.dtbo"},
            {"name": "alor-camera-sensor-qrd.dtbo"},
            {"name": "alor-camera-sensor-rcm-peach.dtbo"},
            {"name": "alor-camera.dtbo"},
        ],
    },
    "alor-interposer": {
        "dtbo_list": [
            # keep sorted
            {"name": "alor-interposer-camera-sensor-cdp.dtbo"},
            {"name": "alor-interposer-camera-sensor-mtp.dtbo"},
            {"name": "alor-interposer-camera-sensor-qrd.dtbo"},
            {"name": "alor-interposer-camera-v2.dtbo"},
            {"name": "alor-interposer-camera.dtbo"},
        ],
    },
    "art": {
        "binary_compatible_with": ["pebble", "artl", "arth", "coast"],
        "dtbo_list": [
            # keep sorted
            {"name": "art-camera-sensor-qrd.dtbo"},
            {"name": "art-camera-sensor.dtbo"},
            {"name": "art-camera-v2.dtbo"},
            {"name": "art-camera.dtbo"},
        ],
    },
    "arth": {
        "dtbo_list": [
            # keep sorted
            {"name": "arth-camera-sensor.dtbo"},
            {"name": "arth-camera.dtbo"},
        ],
    },
    "artl": {
        "dtbo_list": [
            # keep sorted
            {"name": "artl-camera-sensor-qrd.dtbo"},
            {"name": "artl-camera-sensor.dtbo"},
            {"name": "artl-camera.dtbo"},
        ],
    },
    "canoe": {
        "binary_compatible_with": ["alor", "alor-interposer"],
        "dtbo_list": [
            # keep sorted
            {"name": "canoe-camera-sensor-cdp.dtbo"},
            {"name": "canoe-camera-sensor-hdk.dtbo"},
            {"name": "canoe-camera-sensor-mtp.dtbo"},
            {"name": "canoe-camera-sensor-qrd.dtbo"},
            {"name": "canoe-camera-sensor-rumi.dtbo"},
            {"name": "canoe-camera-v2.dtbo"},
            {"name": "canoe-camera.dtbo"},
            {"name": "whale-camera.dtbo"},
        ],
    },
    "cape": {
        "dtbo_list": [
            # keep sorted
            {"name": "cape-camera-sensor-cdp.dtbo"},
            {"name": "cape-camera-sensor-mtp.dtbo"},
            {"name": "cape-camera-sensor-qrd.dtbo"},
            {"name": "cape-camera.dtbo"},
        ],
    },
    "coast": {
        "dtbo_list": [
        ],
    },
    "diwali": {
        "dtbo_list": [
            # keep sorted
            {"name": "diwali-camera-sensor-idp.dtbo"},
            {"name": "diwali-camera-sensor-qrd.dtbo"},
            {"name": "diwali-camera.dtbo"},
        ],
    },
    "kalama": {
        "dtbo_list": [
            # keep sorted
            {"name": "kalama-camera-sensor-cdp.dtbo"},
            {"name": "kalama-camera-sensor-hdk.dtbo"},
            {"name": "kalama-camera-sensor-mtp.dtbo"},
            {"name": "kalama-camera-sensor-qrd.dtbo"},
            {"name": "kalama-camera.dtbo"},
            {"name": "kalama-sg-hhg-camera-sensor.dtbo"},
            {"name": "kalama-sg-hhg-camera.dtbo"},
        ],
    },
    "kera": {
        "dtbo_list": [
            # keep sorted
            {"name": "kera-camera-sensor-cdp.dtbo"},
            {"name": "kera-camera-sensor-mtp.dtbo"},
            {"name": "kera-camera-sensor-qrd.dtbo"},
            {"name": "kera-camera-sensor-rcm.dtbo"},
            {"name": "kera-camera.dtbo"},
        ],
    },
    "parrot-tuivm": {
        "dtbo_list": [
            # keep sorted
            {"name": "parrot-camera.dtbo"},
        ],
    },
    "pebble": {
        "dtbo_list": [
            # keep sorted
            {"name": "pebble-camera-sensor.dtbo"},
            {"name": "pebble-camera.dtbo"},
        ],
    },
    "pineapple": {
        "dtbo_list": [
            # keep sorted
            {"name": "pineapple-camera-sensor-cdp.dtbo"},
            {"name": "pineapple-camera-sensor-hdk.dtbo"},
            {"name": "pineapple-camera-sensor-mtp.dtbo"},
            {"name": "pineapple-camera-sensor-qrd.dtbo"},
            {"name": "pineapple-camera-v2.dtbo"},
            {"name": "pineapple-camera.dtbo"},
        ],
    },
    "pineapple-tuivm": {
        "dtbo_list": [
            # keep sorted
            {"name": "trustedvm-pineapple-camera-sensor-cdp.dtbo"},
            {"name": "trustedvm-pineapple-camera-sensor-mtp.dtbo"},
            {"name": "trustedvm-pineapple-camera-sensor-qrd.dtbo"},
        ],
    },
    "sun": {
        "binary_compatible_with": ["tuna"],
        "dtbo_list": [
            # keep sorted
            {"name": "sun-camera-sensor-cdp.dtbo"},
            {"name": "sun-camera-sensor-hdk.dtbo"},
            {"name": "sun-camera-sensor-mtp.dtbo"},
            {"name": "sun-camera-sensor-qrd.dtbo"},
            {"name": "sun-camera-sensor-rumi.dtbo"},
            {"name": "sun-camera.dtbo"},
        ],
    },
    "tuna": {
        "dtbo_list": [
            # keep sorted
            {"name": "tuna-camera-sensor-cdp.dtbo"},
            {"name": "tuna-camera-sensor-mtp.dtbo"},
            {"name": "tuna-camera-sensor-qrd.dtbo"},
            {"name": "tuna-camera.dtbo"},
        ],
    },
    "waipio": {
        "dtbo_list": [
            # keep sorted
            {"name": "waipio-camera-overlay-v2.dtbo"},
            {"name": "waipio-camera-sensor-cdp.dtbo"},
            {"name": "waipio-camera-sensor-mtp.dtbo"},
            {"name": "waipio-camera-sensor-qrd.dtbo"},
            {"name": "waipio-camera.dtbo"},
        ],
    },
}
_platform_map["parrot-oemvm"] = _platform_map["parrot-tuivm"]
_platform_map["pineapple-oemvm"] = _platform_map["pineapple-tuivm"]

def _get_dtb_lists(target, dt_overlay_supported):
    if not target in _platform_map:
        fail("{} not in device tree platform map!".format(target))

    ret = {
        "dtb_list": [],
        "dtbo_list": [],
    }

    for dtb_node in [target] + _platform_map[target].get("binary_compatible_with", []):
        ret["dtb_list"].extend(_platform_map[dtb_node].get("dtb_list", []))
        if dt_overlay_supported:
            ret["dtbo_list"].extend(_platform_map[dtb_node].get("dtbo_list", []))
        else:
            for dtb in _platform_map[dtb_node].get("dtb_list", []):
                dtb_base = dtb["name"].replace(".dtb", "")
                for dtbo in _platform_map[dtb_node].get("dtbo_list", []):
                    if not dtbo.get("apq", True) and dtb.get("apq", False):
                        continue

                    dtbo_base = dtbo["name"].replace(".dtbo", "")
                    ret["dtb_list"].append({"name": "{}-{}.dtb".format(dtb_base, dtbo_base)})

    return ret

def get_dtb_list(target, dt_overlay_supported = True):
    return [dtb["name"] for dtb in _get_dtb_lists(target, dt_overlay_supported).get("dtb_list", [])]

def get_dtbo_list(target, dt_overlay_supported = True):
    return [dtb["name"] for dtb in _get_dtb_lists(target, dt_overlay_supported).get("dtbo_list", [])]

def get_all_targets_list():
    return [t for t in _platform_map]

def get_dtbo_ids(target, dt_overlay_supported = True):
    ids = []
    for dtb_node in [target] + _platform_map[target].get("binary_compatible_with", []):
        for dtbo in _platform_map[dtb_node].get("dtbo_list", []):
            ids.append(dtbo.get("id", "0x00000000"))
    return ids
