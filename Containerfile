# SPDX-FileCopyrightText: Copyright (c) 2022-2026 Oğuz Toraman <oguz.toraman@tutanota.com>
# SPDX-License-Identifier: LGPL-3.0-only

FROM fedora:44

RUN dnf install -y cmake ninja-build gcc-c++ python3-pip \
    && dnf clean all

RUN pip install --no-cache-dir clang-format==22.1.8

WORKDIR /project
