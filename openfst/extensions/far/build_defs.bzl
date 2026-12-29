# Copyright 2026 The OpenFst Authors.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

"""Helper library to define BUILD rules for FAR manipulation."""

def _convert_far_types_impl(ctx):
    """Converts FAR and/or FST types with Bazel path mapping."""
    out = ctx.outputs.far_out
    args = ctx.actions.args()
    args.add("convert")
    if ctx.attr.far_type:
        args.add("--far_type=" + ctx.attr.far_type)
    if ctx.attr.fst_type:
        args.add("--fst_type=" + ctx.attr.fst_type)
    args.add_all(ctx.attr.extra_args)

    # Pass File objects directly so Bazel path mapping strips target-config
    # prefixes from input and output paths at execution time.
    args.add(ctx.file.far_in)
    args.add(out)

    ctx.actions.run(
        executable = ctx.executable.tool,
        inputs = [ctx.file.far_in],
        outputs = [out],
        arguments = [args],
        mnemonic = "ConvertFarTypes",
        progress_message = (
            "Converting FST type in FAR %{input} ==> %{output} %{label}"
        ),
        execution_requirements = {"supports-path-mapping": "1"},
    )
    return [
        DefaultInfo(
            files = depset([out]),
            runfiles = ctx.runfiles(files = [out]),
        ),
    ]

_convert_far_types = rule(
    implementation = _convert_far_types_impl,
    attrs = {
        "extra_args": attr.string_list(),
        "far_in": attr.label(allow_single_file = True, mandatory = True),
        "far_out": attr.output(mandatory = True),
        "far_type": attr.string(),
        "fst_type": attr.string(),
        "tool": attr.label(
            executable = True,
            allow_files = True,
            cfg = "exec",
            mandatory = True,
        ),
    },
    # Emit outputs under genfiles/ for parity with native.genrule, since
    # downstream consumers may reference genfiles output paths directly.
    # buildifier: disable=output-to-genfiles
    output_to_genfiles = True,
)

def convert_far_types(
        name,
        far_in,
        far_out,
        far_type = None,
        fst_type = None,
        far_binary_rule = None,
        extra_args = None,
        **kwds):
    """Converts the FAR type and/or FST types in a FAR, writing a new FAR.

    Args:
      name: The BUILD rule name.
      far_in: The input FAR file.
      far_out: The output FAR file with converted FST types.
      far_type: An optional string specifying the desired type of the FAR in far_out.
                If None, the input FAR's type will be used.
      fst_type: An optional string specifying the desired type of the FSTs in far_out.
      far_binary_rule: Allows specifying a custom far cc_binary target to perform the conversion.
                       If specified, the given target must be compatible with the default far
                       binary target ("//openfst/static:far").
      extra_args: Optional additional flags to pass to convert invocation.
                If None, each FST will retain its input type.
      **kwds: Attributes common to all BUILD rules, e.g., testonly, visibility.
    """

    farconvert_rule = far_binary_rule or "//openfst/static:far"
    if not far_type and not fst_type:
        fail("No-op conversion for FAR %s." % far_in)

    _convert_far_types(
        name = name,
        tool = farconvert_rule,
        far_in = far_in,
        far_out = far_out,
        far_type = far_type or "",
        fst_type = fst_type or "",
        extra_args = [arg for arg in (extra_args or "").split(" ") if arg],
        **kwds,
    )

def extract_fsts_from_far(name, far, fsts, far_binary_rule = None, **kwds):
    """Given a FAR (FST archive), we'll extract individual FST files from it.

    Args:
      name: The BUILD rule name.
      far: The source FAR from which we'll find the FSTs.
      fsts: A list of FSTs to extract from the far.  Each argument should be a
            filename with a '.fst' extension.
      far_binary_rule: Allows specifying a custom far cc_binary target to perform the extraction.
                       If specified, the given target must be compatible with the default far
                       binary target ("//openfst/static:far").
      **kwds: Attributes common to all BUILD rules, e.g., testonly, visibility.
    """

    farextract_rule = far_binary_rule or "//openfst/static:far"
    fst_extension = ".fst"

    fst_prefixes = ""
    for fst in fsts:
        if not fst.endswith(fst_extension):
            fail("FST output must end with .fst extension: %s" % fst)
        if fst_prefixes:
            fst_prefixes += ","
        fst_prefixes += fst[:-len(fst_extension)]

    farextract_cmd = "$(location %s) extract" % farextract_rule
    farextract_cmd += " --keys=%s" % fst_prefixes
    farextract_cmd += " --filename_prefix=$(@D)/"
    farextract_cmd += " --filename_suffix=%s" % fst_extension
    farextract_cmd += " $(location %s)" % far

    native.genrule(
        name = name,
        srcs = [far],
        tools = [farextract_rule],
        outs = fsts,
        cmd = farextract_cmd,
        **kwds,
    )
