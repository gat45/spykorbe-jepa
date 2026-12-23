# Copyright (c) Meta Platforms, Inc. and affiliates.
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

# Muse wake word: the SDK-owned session core, audio rings, microfrontend
# features, detector, and the ExecuTorch runner (ESP-NN delegate).
# models/hey_muse.pte is embedded here; models/README.md describes it.
#
# With MUSE_WAKEWORD_ENABLE=n this registers empty: no sources and no include
# directories. The ExecuTorch and microfrontend registry components are
# declared in this component's idf_component.yml with a rule on
# MUSE_WAKEWORD_EXECUTORCH, so builds without the feature don't download them,
# and the component manager adds them to this component's requirements only
# when they are part of the build.
set(srcs)
set(includes)
if(CONFIG_MUSE_WAKEWORD_ENABLE)
    list(APPEND srcs "muse_wakeword_core.c" "ww_detector.c" "ww_frontend.c" "skyorbe_runner.c" "skyorbe_match.c")
    list(APPEND includes "include")
endif()

# Requirements are collected in an early pass before Kconfig values exist,
# so they are unconditional.
idf_component_register(
    SRCS ${srcs}
    INCLUDE_DIRS ${includes}
    PRIV_REQUIRES esp_timer
)
if(NOT CONFIG_MUSE_WAKEWORD_ENABLE)
    return()
endif()

# The model runs entirely in ExecuTorch's ESP-NN delegate: the program has
# no CPU operators, so it needs no kernel bundle (and no executorch Python
# at build time). Declaring only the backend links the runtime and the
# delegate, nothing else.
## Template runner: no ExecuTorch delegate or embedded Hey Muse model.
# Identical features on every build: no FMA contraction in the quantizer.
set_source_files_properties(ww_frontend.c PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
