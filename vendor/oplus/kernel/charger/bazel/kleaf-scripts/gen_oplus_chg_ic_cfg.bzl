load("//build/kernel/kleaf:hermetic_tools.bzl", "hermetic_genrule")

visibility("//vendor/oplus/kernel/charger/bazel/...")

def oplus_chg_ic_cfg(
        name,
        input_file,
        ic_def_file,
        header = False,
        auto_source = False,
        auto_debug = False,
        markdown = False,
        merge = False):
    if len(input_file) != 1:
        fail("oplus_chg_ic_cfg: input_file must contain exactly one file, got %s" % input_file)

    cfg_file = input_file[0]
    outs = []
    cmd_args = [
        "python3 $(location v2/scripts/ic_cfg_parse.py)",
        "$(location %s)" % cfg_file,
    ]

    if header:
        outs.append("{}/oplus_chg_ic_cfg.h".format(name))
        cmd_args.append("-hd $(execpath {}/oplus_chg_ic_cfg.h)".format(name))
    if auto_source:
        outs.append("{}/oplus_chg_ic_cfg_str.h".format(name))
        cmd_args.append("-s $(execpath {}/oplus_chg_ic_cfg_str.h)".format(name))
    if auto_debug:
        outs.append("{}/oplus_chg_ic_auto_debug.h".format(name))
        cmd_args.append("-df $(execpath {}/oplus_chg_ic_auto_debug.h)".format(name))
    if markdown:
        outs.append("{}/oplus_chg_ic_cfg.md".format(name))
        cmd_args.append("-md $(execpath {}/oplus_chg_ic_cfg.md)".format(name))
    if merge:
        outs.append("{}/oplus_chg_ic_cfg.json".format(name))
        cmd_args.append("-m $(execpath {}/oplus_chg_ic_cfg.json)".format(name))

    hermetic_genrule(
        name = name,
        srcs = input_file + ic_def_file,
        outs = outs,
        tools = ["v2/scripts/ic_cfg_parse.py"],
        cmd = " \\\n            ".join(cmd_args),
    )
