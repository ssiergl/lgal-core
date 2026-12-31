# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

idf_component_register(
    SRCS "main.cpp"
    EMBED_TXTFILES "texts.js"
    REQUIRES lgal_core lgal_display
)
