load("@bazel_skylib//lib:sets.bzl", "sets")

_platform_map = {
    "alor": {
        "dtbo_list": [
            # keep sorted
            {"name": "alor-vidc.dtbo"},
        ],
    },
    "alor-interposer": {
        "dtbo_list": [
        ],
    },
    "art": {
        "binary_compatible_with": ["pebble", "artl", "arth", "coast"],
        "dtbo_list": [
            # keep sorted
            {"name": "art-vidc.dtbo"},
            {"name": "artlh-vidc.dtbo"},
        ],
    },
    "arth": {
        "dtbo_list": [
        ],
    },
    "artl": {
        "dtbo_list": [
        ],
    },
    "canoe": {
        "binary_compatible_with": ["alor", "alor-interposer"],
        "dtbo_list": [
            # keep sorted
            {"name": "canoe-vidc-v2.dtbo"},
            {"name": "canoe-vidc-v3.dtbo"},
            {"name": "canoe-vidc.dtbo"},
        ],
    },
    "coast": {
        "dtbo_list": [
        ],
    },
    "kalama": {
        "dtbo_list": [
            # keep sorted
            {"name": "kalama-vidc-v2.dtbo"},
            {"name": "kalama-vidc.dtbo"},
        ],
    },
    "kera": {
        "dtbo_list": [
            # keep sorted
            {"name": "kera-vidc.dtbo"},
        ],
    },
    "niobe": {
        "dtbo_list": [
            # keep sorted
            {"name": "niobe-vidc.dtbo"},
        ],
    },
    "pebble": {
        "dtbo_list": [
            # keep sorted
            {"name": "pebble-vidc.dtbo"},
        ],
    },
    "pikachu": {
        "dtbo_list": [
            # keep sorted
            {"name": "pikachu-vidc.dtbo"},
        ],
    },
    "pineapple": {
        "dtbo_list": [
            # keep sorted
            {"name": "pineapple-vidc-v2.dtbo"},
            {"name": "pineapple-vidc.dtbo"},
        ],
    },
    "ravelin": {
        "dtbo_list": [
            # keep sorted
            {"name": "ravelin-vidc.dtbo"},
        ],
    },
    "seraph": {
        "dtbo_list": [
            # keep sorted
            {"name": "seraph-vidc-v2.dtbo"},
            {"name": "seraph-vidc.dtbo"},
        ],
    },
    "shikra": {
        "dtbo_list": [
            # keep sorted
            {"name": "shikra-vidc.dtbo"},
        ],
    },
    "sun": {
        "binary_compatible_with": ["tuna"],
        "dtbo_list": [
            # keep sorted
            {"name": "sun-vidc-v2.dtbo"},
            {"name": "sun-vidc.dtbo"},
        ],
    },
    "tuna": {
        "dtbo_list": [
            # keep sorted
            {"name": "tuna-vidc.dtbo"},
        ],
    },
    "waipio": {
        "dtbo_list": [
            # keep sorted
            {"name": "waipio-vidc.dtbo"},
        ],
    },
    "x1e80100": {
        "dtbo_list": [
            # keep sorted
            {"name": "x1e80100-vidc.dtbo"},
        ],
    },
}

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
