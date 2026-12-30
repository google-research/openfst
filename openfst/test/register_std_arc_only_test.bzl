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

"""Analysis tests for //openfst/lib:register_std_arc_only."""

load("@bazel_skylib//lib:unittest.bzl", "analysistest", "asserts")

_REGISTRATION_TARGETS = {
    "arc_lookahead": "//openfst/extensions/lookahead:arc_lookahead-fst",
    "fst_types": "//openfst/lib:fst-types",
    "ilabel_lookahead": "//openfst/extensions/lookahead:ilabel_lookahead-fst",
    "ngram": "//openfst/extensions/ngram:ngram-fst-file",
    "olabel_lookahead": "//openfst/extensions/lookahead:olabel_lookahead-fst",
    "phi": "//openfst/extensions/special:phi-fst",
    "rho": "//openfst/extensions/special:rho-fst",
    "sigma": "//openfst/extensions/special:sigma-fst",
}

def _has_std_arc_only_define(actions):
    for action in actions:
        if action.mnemonic == "CppCompile" and action.argv:
            for arg in action.argv:
                if arg in (
                    "-DOPENFST_REGISTER_STD_ARC_ONLY",
                    "/DOPENFST_REGISTER_STD_ARC_ONLY",
                ):
                    return True
    return False

def _register_std_arc_only_analysis_test_impl(ctx):
    env = analysistest.begin(ctx)
    target = analysistest.target_under_test(env)
    actions = analysistest.target_actions(env)
    has_compile = any([a.mnemonic == "CppCompile" for a in actions])
    asserts.true(env, has_compile, "Expected CppCompile action on %s" % target.label)
    has_define = _has_std_arc_only_define(actions)
    if ctx.attr.expect_define:
        asserts.true(
            env,
            has_define,
            "Expected OPENFST_REGISTER_STD_ARC_ONLY define on %s" % target.label,
        )
    else:
        asserts.false(
            env,
            has_define,
            "Did not expect OPENFST_REGISTER_STD_ARC_ONLY define on %s" % target.label,
        )
    return analysistest.end(env)

# Resolve relative to this repo rather than @bazel_skylib where
# analysistest.make invokes analysis_test_transition.
_REGISTER_STD_ARC_ONLY_FLAG = str(Label("//openfst/lib:register_std_arc_only"))

_default_define_analysis_test = analysistest.make(
    _register_std_arc_only_analysis_test_impl,
    attrs = {"expect_define": attr.bool(default = False)},
    config_settings = {
        _REGISTER_STD_ARC_ONLY_FLAG: False,
    },
)

_enabled_define_analysis_test = analysistest.make(
    _register_std_arc_only_analysis_test_impl,
    attrs = {"expect_define": attr.bool(default = True)},
    config_settings = {
        _REGISTER_STD_ARC_ONLY_FLAG: True,
    },
)

def register_std_arc_only_analysis_test_suite(name):
    """Creates analysis tests verifying define propagation for both flag values.

    Args:
      name: Name of the generated test_suite target.
    """
    test_names = []
    for suffix, target in _REGISTRATION_TARGETS.items():
        default_name = "%s_%s_default_test" % (name, suffix)
        enabled_name = "%s_%s_enabled_test" % (name, suffix)
        _default_define_analysis_test(
            name = default_name,
            target_under_test = target,
        )
        _enabled_define_analysis_test(
            name = enabled_name,
            target_under_test = target,
        )
        test_names.extend([default_name, enabled_name])
    native.test_suite(
        name = name,
        tests = test_names,
    )
