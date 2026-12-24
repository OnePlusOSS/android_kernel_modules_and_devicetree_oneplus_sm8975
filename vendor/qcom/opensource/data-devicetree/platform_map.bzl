load("@bazel_skylib//lib:sets.bzl", "sets")

_platform_map = {
    "alor": {
        "dtbo_list": [
            # keep sorted
            {"name": "alor-ipa.dtbo"},
            {"name": "alor-smem-mailbox.dtbo"},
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
            {"name": "art-ipa.dtbo"},
            {"name": "art-smem-mailbox.dtbo"},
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
    "blair": {
        "dtbo_list": [
            # keep sorted
            {"name": "blair-ipa.dtbo"},
        ],
    },
    "canoe": {
        "binary_compatible_with": ["alor", "alor-interposer"],
        "dtbo_list": [
            # keep sorted
            {"name": "canoe-ipa.dtbo"},
            {"name": "canoe-smem-mailbox.dtbo"},
        ],
    },
    "cliffs": {
        "dtbo_list": [
            # keep sorted
            {"name": "cliffs-ipa.dtbo"},
        ],
    },
    "coast": {
        "dtbo_list": [
        ],
    },
    "holi": {
        "dtbo_list": [
            # keep sorted
            {"name": "holi-ipa.dtbo"},
        ],
    },
    "kalama": {
        "dtbo_list": [
            # keep sorted
            {"name": "kalama-ipa.dtbo"},
        ],
    },
    "monaco": {
        "dtbo_list": [
            # keep sorted
            {"name": "monaco-ipa.dtbo"},
        ],
    },
    "parrot-tuivm": {
        "dtbo_list": [
            # keep sorted
            {"name": "parrot-ipa.dtbo"},
        ],
    },
    "pebble": {
        "dtbo_list": [
            # keep sorted
            {"name": "pebble-ipa.dtbo"},
            {"name": "pebble-smem-mailbox.dtbo"},
        ],
    },
    "pineapple": {
        "dtbo_list": [
            # keep sorted
            {"name": "pineapple-ipa.dtbo"},
        ],
    },
    "ravelin": {
        "dtbo_list": [
            # keep sorted
            {"name": "ravelin-ipa.dtbo"},
        ],
    },
    "sun": {
        "binary_compatible_with": ["tuna"],
        "dtbo_list": [
            # keep sorted
            {"name": "smem-mailbox.dtbo"},
            {"name": "sun-ipa.dtbo"},
        ],
    },
    "tuna": {
        "dtbo_list": [
        ],
    },
    "vienna": {
        "dtbo_list": [
            # keep sorted
            {"name": "vienna-ipa.dtbo"},
        ],
    },
    "yupik": {
        "dtbo_list": [
            # keep sorted
            {"name": "yupik-ipa.dtbo"},
        ],
    },
}
_platform_map["parrot-oemvm"] = _platform_map["parrot-tuivm"]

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
