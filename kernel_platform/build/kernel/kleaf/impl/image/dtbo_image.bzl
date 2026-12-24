# Copyright (C) 2022 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#       http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

"""Build dtbo."""

load("//build/kernel/kleaf:hermetic_tools.bzl", "hermetic_toolchain")
load(":common_providers.bzl", "KernelSerializedEnvInfo")
load(":debug.bzl", "debug")
load(":utils.bzl", "kernel_utils", "utils")

visibility("//build/kernel/kleaf/...")

def _get_deprecation_warning(ctx):
    # Omit the warning if opts have been provided.
    if ctx.attr.opts:
        return ""
    return """
          if [[ -n ${{MKDTIMG_FLAGS}} ]] ; then
            KLEAF_MKDTIMG_FLAGS=$(echo "${{MKDTIMG_FLAGS% }}" | sed '/^$/d' | sed 's/\\S*/  "&",/g')
            echo "WARNING: MKDTIMG_FLAGS from build.config is DEPRECATED!." >&2
            echo "Use dtbo_image(opts=...) instead." >&2
            echo "opts = [\n${{KLEAF_MKDTIMG_FLAGS}}" >&2
            echo "],\nto {dtbo_target} target." >&2
            unset KLEAF_MKDTIMG_FLAGS
          fi
    """.format(dtbo_target = str(ctx.label.name))

def _get_mkdtimg_opts_cmd(ctx):
    if ctx.attr.opts:
        return " ".join(ctx.attr.opts)

    # Fallback to previous behavior, until is fully deprecated.
    return "${MKDTIMG_FLAGS}"

def _dtbo_image_impl(ctx):
    hermetic_tools = hermetic_toolchain.get(ctx)
    transitive_inputs = []

    if ctx.attr.kernel_build:
        # buildifier: disable=print
        print("""\
WARNING: {}: dtbo_image(kernel_build=) is deprecated. Do not set it.
Use dtbo_image(opts=...) instead (`opts` should be the same as `MKDTIMG_FLAGS`).
""".format(
            ctx.label.name,
        ))
        command = kernel_utils.setup_serialized_env_cmd(
            serialized_env_info = ctx.attr.kernel_build[KernelSerializedEnvInfo],
            restore_out_dir_cmd = utils.get_check_sandbox_cmd(),
        )
        tools = ctx.attr.kernel_build[KernelSerializedEnvInfo].tools
        transitive_inputs.append(ctx.attr.kernel_build[KernelSerializedEnvInfo].inputs)
    else:  # Use only hermetic setup
        tools = hermetic_tools.deps
        command = hermetic_tools.setup

    out_name = ctx.attr.out or (ctx.label.name + "/dtbo.img")
    output = ctx.actions.declare_file(out_name)
    dtbo_staging_dir = output.dirname + "/staging"
    inputs = []
    transitive_inputs += [target.files for target in ctx.attr.srcs]
    command += _get_deprecation_warning(ctx)
    mkdtimg_opts_cmd = _get_mkdtimg_opts_cmd(ctx)
    dtbo_tool = ctx.attr.tool

    if ctx.file.config_file:
        inputs.append(ctx.file.config_file)
        command += """
                  mkdir -p {dtbo_staging_dir}
                  cp {srcs} {dtbo_staging_dir}

                # make dtbo
                  {dtbo_tool} cfg_create {output} {config} {mkdtimg_opts} -d {dtbo_staging_dir}
                  rm -rf {dtbo_staging_dir}
        """.format(
            output = output.path,
            srcs = " ".join([f.path for f in ctx.files.srcs]),
            config = ctx.file.config_file.path,
            dtbo_staging_dir = dtbo_staging_dir,
            mkdtimg_opts = mkdtimg_opts_cmd,
            dtbo_tool = dtbo_tool,
        )
    else:
        command += """
                # make dtbo
                  {dtbo_tool} create {output} {mkdtimg_opts} {srcs}
        """.format(
            output = output.path,
            srcs = " ".join([f.path for f in ctx.files.srcs]),
            mkdtimg_opts = mkdtimg_opts_cmd,
            dtbo_tool = dtbo_tool,
        )

    debug.print_scripts(ctx, command)
    ctx.actions.run_shell(
        mnemonic = "DtboImage",
        inputs = depset(inputs, transitive = transitive_inputs),
        outputs = [output],
        tools = tools,
        progress_message = "Building dtbo image %{label}",
        command = command,
    )
    return DefaultInfo(files = depset([output]))

dtbo_image = rule(
    implementation = _dtbo_image_impl,
    doc = """Build `dtb` or `dtbo` partition image.

        The partition image contains a `dt_table_entry` table header, as specified in
        [DTB and DTBO partitions](https://source.android.com/docs/core/architecture/dto/partitions).

        **Note**: Despite the name, this can be used to build the `dtb` **partition** image.
        However, it is not for concatenated DT blobs (`*.dtb`) embedded in the `boot` or
        `vendor_boot` image. Use [`dtb_image`](#dtb_image) for that purpose.
    """,
    attrs = {
        "kernel_build": attr.label(
            doc = "**DEPRECATED.** Set opts using the values in `MKDTIMG_FLAGS` instead.",
        ),
        "opts": attr.string_list(
            doc = "Flags passed to `mkdtimg` tool. Successor of `MKDTIMG_FLAGS` ",
        ),
        "srcs": attr.label_list(
            allow_files = True,
            doc = """
                List of `*.dtbo` files used to package the `dtbo.img`. This corresponds to
                `MKDTIMG_DTBOS` in build configs; see example below.

                Example:
                ```
                kernel_build(
                    name = "tuna_kernel",
                    outs = [
                        "path/to/foo.dtbo",
                        "path/to/bar.dtbo",
                    ],
                )
                dtbo(
                    name = "tuna_images",
                    kernel_build = ":tuna_kernel",
                    srcs = [
                        ":tuna_kernel/path/to/foo.dtbo",
                        ":tuna_kernel/path/to/bar.dtbo",
                    ],
                )
                ```
            """,
        ),
        "config_file": attr.label(
            allow_single_file = True,
            doc = """A config file to create dtbo image by cfg_create command.

            If set, use mkdtimg cfg_create with the given config file, instead of mkdtimg create""",
        ),
        "_debug_print_scripts": attr.label(
            default = "//build/kernel/kleaf:debug_print_scripts",
        ),
        "out": attr.string(
            doc = """Name of the `dtbo` image.

            Default to `<name>/dtbo.img` if not set.
        """,
        ),
        "tool": attr.string(
            default = "mkdtimg",
            doc = """Name of the tool called to generate the dtbo image.

            Supported tools are `mkdtimg` and `mkdtboimg`. Default to `mkdtimg`
            if not set.  """,
            values = [
                "mkdtimg",
                "mkdtboimg",
            ],
        ),
    },
    subrules = [
        utils.get_check_sandbox_cmd,
    ],
    toolchains = [
        hermetic_toolchain.type,
    ],
)
