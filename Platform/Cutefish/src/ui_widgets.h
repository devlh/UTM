// SPDX-License-Identifier: Apache-2.0
// Native Cutefish OS port of UTM - Shared CutefishToolkit Styled Widgets & Icons

#pragma once

#include "vm_instance.h"

#include "base/timer.h"
#include "ui/animation.h"
#include "ui/icon.h"
#include "ui/image.h"
#include "ui/label.h"
#include "ui/layout.h"
#include "ui/painter.h"
#include "ui/theme.h"
#include "ui/view.h"
#include "ui/window.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>

namespace utm::ui_ext {

inline bool isSpanishLocale()
{
    for (const char* var : {"LC_ALL", "LC_MESSAGES", "LANGUAGE", "LANG"}) {
        const char* val = std::getenv(var);
        if (val && *val) {
            return std::strncmp(val, "es", 2) == 0;
        }
    }
    return false;
}

inline std::string tr(const char* en, const char* es)
{
    return isSpanishLocale() ? std::string(es) : std::string(en);
}

inline void registerUtmGlyphs()
{
    static bool registered = false;
    if (registered)
        return;
    registered = true;

    using cutefish::ui::Icon;
    Icon::registerGlyph("utm-play",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><path d="M4.5 2.8C4.5 2.2 5.15 1.85 5.68 2.18L13.2 6.88C13.7 7.2 13.7 7.92 13.2 8.24L5.68 12.94C5.15 13.27 4.5 12.92 4.5 12.32V2.8Z" fill="#000"/></svg>)");
    Icon::registerGlyph("utm-pause",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><rect x="3.5" y="2.5" width="3.2" height="11" rx="1" fill="#000"/><rect x="9.3" y="2.5" width="3.2" height="11" rx="1" fill="#000"/></svg>)");
    Icon::registerGlyph("utm-stop",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><rect x="3" y="3" width="10" height="10" rx="2" fill="#000"/></svg>)");
    Icon::registerGlyph("utm-restart",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><path d="M8 2.5A5.5 5.5 0 1 1 2.8 6.2H4.4A4 4 0 1 0 8 4V6L5 3.25L8 0.5V2.5Z" fill="#000"/></svg>)");
    Icon::registerGlyph("utm-settings",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><path d="M6.8 1.5H9.2L9.6 3.3C10.1 3.5 10.5 3.7 10.9 4.1L12.7 3.5L13.9 5.6L12.5 6.9C12.6 7.3 12.6 7.6 12.6 8C12.6 8.4 12.6 8.7 12.5 9.1L13.9 10.4L12.7 12.5L10.9 11.9C10.5 12.3 10.1 12.5 9.6 12.7L9.2 14.5H6.8L6.4 12.7C5.9 12.5 5.5 12.3 5.1 11.9L3.3 12.5L2.1 10.4L3.5 9.1C3.4 8.7 3.4 8.4 3.4 8C3.4 7.6 3.4 7.3 3.5 6.9L2.1 5.6L3.3 3.5L5.1 4.1C5.5 3.7 5.9 3.5 6.4 3.3L6.8 1.5ZM8 5.8A2.2 2.2 0 1 0 8 10.2A2.2 2.2 0 0 0 8 5.8Z" fill="#000"/></svg>)");
    Icon::registerGlyph("utm-display",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><path d="M2.5 2.5H13.5A1.5 1.5 0 0 1 15 4V10.5A1.5 1.5 0 0 1 13.5 12H9.2V13.5H11V14.8H5V13.5H6.8V12H2.5A1.5 1.5 0 0 1 1 10.5V4A1.5 1.5 0 0 1 2.5 2.5ZM2.5 4V10.5H13.5V4H2.5Z" fill="#000"/></svg>)");
    Icon::registerGlyph("utm-disc",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><path d="M8 1.5A6.5 6.5 0 1 0 8 14.5A6.5 6.5 0 0 0 8 1.5ZM8 6A2 2 0 1 1 8 10A2 2 0 0 1 8 6Z" fill="#000"/></svg>)");
    Icon::registerGlyph("utm-chip",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><path d="M5 1H6.5V3H9.5V1H11V3H12A1 1 0 0 1 13 4V5H15V6.5H13V9.5H15V11H13V12A1 1 0 0 1 12 13H11V15H9.5V13H6.5V15H5V13H4A1 1 0 0 1 3 12V11H1V9.5H3V6.5H1V5H3V4A1 1 0 0 1 4 3H5V1ZM4.5 4.5V11.5H11.5V4.5H4.5ZM6 6H10V10H6V6Z" fill="#000"/></svg>)");
    Icon::registerGlyph("utm-fullscreen",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><path d="M2 2H6.5V3.6H3.6V6.5H2V2ZM9.5 2H14V6.5H12.4V3.6H9.5V2ZM2 9.5H3.6V12.4H6.5V14H2V9.5ZM12.4 9.5H14V14H9.5V12.4H12.4V9.5Z" fill="#000"/></svg>)");
    Icon::registerGlyph("utm-folder",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><path d="M2 3A1.5 1.5 0 0 1 3.5 1.5H6.3L7.8 3.2H12.5A1.5 1.5 0 0 1 14 4.7V12.5A1.5 1.5 0 0 1 12.5 14H3.5A1.5 1.5 0 0 1 2 12.5V3Z" fill="#000"/></svg>)");
    Icon::registerGlyph("utm-snapshot",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><path d="M5.5 2.5L6.5 4H12.5A1.5 1.5 0 0 1 14 5.5V12A1.5 1.5 0 0 1 12.5 13.5H3.5A1.5 1.5 0 0 1 2 12V5.5A1.5 1.5 0 0 1 3.5 4H4.5L5.5 2.5ZM8 6.2A2.6 2.6 0 1 0 8 11.4A2.6 2.6 0 0 0 8 6.2Z" fill="#000"/></svg>)");
    Icon::registerGlyph("utm-download",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><path d="M7.2 2H8.8V8.4L11.1 6.1L12.2 7.2L8 11.4L3.8 7.2L4.9 6.1L7.2 8.4V2ZM2.5 12.4H13.5V14H2.5V12.4Z" fill="#000"/></svg>)");

    // macOS UTM toolbar outline glyphs (for HeaderButtonGroup segments)
    Icon::registerGlyph("utm-mac-power",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><path d="M8 1.8V7.6" stroke="#000" stroke-width="1.45" stroke-linecap="round"/><path d="M4.6 3.7A5.4 5.4 0 1 0 11.4 3.7" fill="none" stroke="#000" stroke-width="1.45" stroke-linecap="round"/></svg>)");
    Icon::registerGlyph("utm-mac-pause",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><rect x="4.6" y="3.2" width="2.1" height="9.6" rx="0.8" fill="#000"/><rect x="9.3" y="3.2" width="2.1" height="9.6" rx="0.8" fill="#000"/></svg>)");
    Icon::registerGlyph("utm-mac-play",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><path d="M5.0 3.3L12.2 8.0L5.0 12.7V3.3Z" fill="none" stroke="#000" stroke-width="1.4" stroke-linejoin="round"/></svg>)");
    Icon::registerGlyph("utm-mac-restart",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><path d="M10.8 3.2L4.2 8.0L10.8 12.8V3.2Z" fill="none" stroke="#000" stroke-width="1.35" stroke-linejoin="round"/></svg>)");
    Icon::registerGlyph("utm-mac-capture",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><path d="M7.5 1.6V3.5M3.3 3.3L4.7 4.7M1.6 7.5H3.5M3.3 11.7L4.7 10.3M11.7 3.3L10.3 4.7" stroke="#000" stroke-width="1.3" stroke-linecap="round"/><path d="M7.4 7.2L13.8 9.6L10.9 10.9L9.6 13.8L7.4 7.2Z" fill="#000"/></svg>)");
    Icon::registerGlyph("utm-mac-resize",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><path d="M3.2 7.2V3.2H7.2M12.8 8.8V12.8H8.8M3.5 3.5L12.5 12.5" fill="none" stroke="#000" stroke-width="1.35" stroke-linecap="round" stroke-linejoin="round"/></svg>)");
    Icon::registerGlyph("utm-mac-usb",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><rect x="6.0" y="2.0" width="4.0" height="2.4" rx="0.5" fill="none" stroke="#000" stroke-width="1.2"/><rect x="5.2" y="4.4" width="5.6" height="5.4" rx="1.0" fill="#000"/><path d="M8 9.8V14.2" stroke="#000" stroke-width="1.5" stroke-linecap="round"/></svg>)");
    Icon::registerGlyph("utm-mac-disc",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><circle cx="8" cy="8" r="5.7" fill="none" stroke="#000" stroke-width="1.35"/><circle cx="8" cy="8" r="1.8" fill="none" stroke="#000" stroke-width="1.2"/><path d="M5.2 5.2L6.6 6.6M9.4 9.4L10.8 10.8" stroke="#000" stroke-width="1.1" stroke-linecap="round"/></svg>)");
    Icon::registerGlyph("utm-mac-folder",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><path d="M2.2 4.2A1.3 1.3 0 0 1 3.5 2.9H6.2L7.5 4.4H12.5A1.3 1.3 0 0 1 13.8 5.7V11.8A1.3 1.3 0 0 1 12.5 13.1H3.5A1.3 1.3 0 0 1 2.2 11.8V4.2Z" fill="none" stroke="#000" stroke-width="1.35"/><circle cx="12.2" cy="4.4" r="2.0" fill="#000"/></svg>)");
    Icon::registerGlyph("utm-mac-windows",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><rect x="2.2" y="4.6" width="8.2" height="7.4" rx="1.3" fill="none" stroke="#000" stroke-width="1.3"/><path d="M5.6 4.6V3.5A1.3 1.3 0 0 1 6.9 2.2H12.5A1.3 1.3 0 0 1 13.8 3.5V9.1A1.3 1.3 0 0 1 12.5 10.4H10.4" fill="none" stroke="#000" stroke-width="1.3"/></svg>)");

    // macOS UTM Main Window Toolbar & Sidebar SF-style outline glyphs
    Icon::registerGlyph("utm-tb-sidebar",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><rect x="1.8" y="2.6" width="12.4" height="10.8" rx="1.8" fill="none" stroke="#000" stroke-width="1.3"/><path d="M6.0 2.6V13.4" stroke="#000" stroke-width="1.3"/><path d="M3.3 5.2H4.6M3.3 7.4H4.6M3.3 9.6H4.6" stroke="#000" stroke-width="1.2" stroke-linecap="round"/></svg>)");
    Icon::registerGlyph("utm-tb-trash",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><path d="M2.8 4.2H13.2M6.0 4.2V2.9A1.0 1.0 0 0 1 7.0 1.9H9.0A1.0 1.0 0 0 1 10.0 2.9V4.2M4.1 4.2L4.7 13.0A1.3 1.3 0 0 0 6.0 14.2H10.0A1.3 1.3 0 0 0 11.3 13.0L11.9 4.2M6.7 6.8V11.6M9.3 6.8V11.6" fill="none" stroke="#000" stroke-width="1.3" stroke-linecap="round" stroke-linejoin="round"/></svg>)");
    Icon::registerGlyph("utm-tb-clone",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><rect x="5.2" y="4.8" width="8.2" height="9.2" rx="1.4" fill="none" stroke="#000" stroke-width="1.3"/><path d="M3.8 11.2H3.4A1.4 1.4 0 0 1 2.0 9.8V3.4A1.4 1.4 0 0 1 3.4 2.0H9.2A1.4 1.4 0 0 1 10.6 3.4V4.8" fill="none" stroke="#000" stroke-width="1.3" stroke-linecap="round"/></svg>)");
    Icon::registerGlyph("utm-tb-share",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><path d="M8.0 10.2V2.1M5.3 4.6L8.0 1.9L10.7 4.6" fill="none" stroke="#000" stroke-width="1.35" stroke-linecap="round" stroke-linejoin="round"/><path d="M4.8 6.8H3.8A1.4 1.4 0 0 0 2.4 8.2V12.8A1.4 1.4 0 0 0 3.8 14.2H12.2A1.4 1.4 0 0 0 13.6 12.8V8.2A1.4 1.4 0 0 0 12.2 6.8H11.2" fill="none" stroke="#000" stroke-width="1.3" stroke-linecap="round"/></svg>)");
    Icon::registerGlyph("utm-tb-sliders",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><path d="M2.2 4.0H8.8M11.6 4.0H13.8M2.2 8.0H4.4M7.2 8.0H13.8M2.2 12.0H9.8M12.6 12.0H13.8" stroke="#000" stroke-width="1.3" stroke-linecap="round"/><circle cx="10.2" cy="4.0" r="1.5" fill="none" stroke="#000" stroke-width="1.3"/><circle cx="5.8" cy="8.0" r="1.5" fill="none" stroke="#000" stroke-width="1.3"/><circle cx="11.2" cy="12.0" r="1.5" fill="none" stroke="#000" stroke-width="1.3"/></svg>)");

    // macOS UTM Welcome Tile 48px circle glyphs (VMPlaceholderView)
    Icon::registerGlyph("utm-tile-plus",
        R"(<svg viewBox="0 0 48 48" xmlns="http://www.w3.org/2000/svg"><circle cx="24" cy="24" r="19" fill="none" stroke="#000" stroke-width="2.4"/><path d="M24 15V33M15 24H33" stroke="#000" stroke-width="2.6" stroke-linecap="round"/></svg>)");
    Icon::registerGlyph("utm-tile-doc",
        R"(<svg viewBox="0 0 48 48" xmlns="http://www.w3.org/2000/svg"><circle cx="24" cy="24" r="19" fill="none" stroke="#000" stroke-width="2.4"/><path d="M18 14.5H26.5L31 19V33.5A1.5 1.5 0 0 1 29.5 35H18.5A1.5 1.5 0 0 1 17 33.5V16A1.5 1.5 0 0 1 18.5 14.5Z" fill="none" stroke="#000" stroke-width="2.2" stroke-linejoin="round"/><path d="M26 14.5V19.5H31" fill="none" stroke="#000" stroke-width="2.0" stroke-linejoin="round"/></svg>)");
    Icon::registerGlyph("utm-tile-book",
        R"(<svg viewBox="0 0 48 48" xmlns="http://www.w3.org/2000/svg"><circle cx="24" cy="24" r="19" fill="none" stroke="#000" stroke-width="2.4"/><path d="M24 17.5C21.8 16.0 18.5 15.8 15.5 16.5V31.5C18.5 30.8 21.8 31.0 24 32.5M24 17.5C26.2 16.0 29.5 15.8 32.5 16.5V31.5C29.5 30.8 26.2 31.0 24 32.5M24 17.5V32.5" fill="none" stroke="#000" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"/></svg>)");
    Icon::registerGlyph("utm-tile-help",
        R"(<svg viewBox="0 0 48 48" xmlns="http://www.w3.org/2000/svg"><circle cx="24" cy="24" r="19" fill="none" stroke="#000" stroke-width="2.4"/><path d="M20.2 19.2A4.2 4.2 0 1 1 26.2 23.0C24.8 23.8 24.0 24.8 24.0 26.8" fill="none" stroke="#000" stroke-width="2.5" stroke-linecap="round"/><circle cx="24" cy="32.2" r="1.6" fill="#000"/></svg>)");

    // macOS UTM Details & Settings SF-style 16px row glyphs
    Icon::registerGlyph("utm-sf-info",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><circle cx="8" cy="8" r="6.1" fill="none" stroke="#000" stroke-width="1.3"/><path d="M8 7.2V11.2" stroke="#000" stroke-width="1.4" stroke-linecap="round"/><circle cx="8" cy="4.9" r="0.85" fill="#000"/></svg>)");
    Icon::registerGlyph("utm-sf-cpu",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><rect x="3.6" y="3.6" width="8.8" height="8.8" rx="1.6" fill="none" stroke="#000" stroke-width="1.3"/><rect x="6.0" y="6.0" width="4.0" height="4.0" rx="0.6" fill="none" stroke="#000" stroke-width="1.1"/><path d="M6 1.6V3.6M10 1.6V3.6M6 12.4V14.4M10 12.4V14.4M1.6 6H3.6M1.6 10H3.6M12.4 6H14.4M12.4 10H14.4" stroke="#000" stroke-width="1.2" stroke-linecap="round"/></svg>)");
    Icon::registerGlyph("utm-sf-desktop",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><rect x="1.8" y="2.4" width="12.4" height="8.6" rx="1.4" fill="none" stroke="#000" stroke-width="1.3"/><path d="M5.4 13.6H10.6M8.0 11.0V13.6" stroke="#000" stroke-width="1.3" stroke-linecap="round"/></svg>)");
    Icon::registerGlyph("utm-sf-memory",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><rect x="1.8" y="4.4" width="12.4" height="6.8" rx="1.2" fill="none" stroke="#000" stroke-width="1.3"/><path d="M4.6 6.6V9.0M8.0 6.6V9.0M11.4 6.6V9.0M4.2 11.2V12.8M6.8 11.2V12.8M9.2 11.2V12.8M11.8 11.2V12.8" stroke="#000" stroke-width="1.2" stroke-linecap="round"/></svg>)");
    Icon::registerGlyph("utm-sf-drive",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><rect x="2.0" y="3.2" width="12.0" height="9.6" rx="1.8" fill="none" stroke="#000" stroke-width="1.3"/><path d="M2.2 9.8H13.8" stroke="#000" stroke-width="1.2"/><circle cx="11.4" cy="11.3" r="0.75" fill="#000"/></svg>)");
    Icon::registerGlyph("utm-sf-network",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><circle cx="8" cy="8" r="6.1" fill="none" stroke="#000" stroke-width="1.3"/><ellipse cx="8" cy="8" rx="2.8" ry="6.1" fill="none" stroke="#000" stroke-width="1.15"/><path d="M2.1 8H13.9" stroke="#000" stroke-width="1.15"/></svg>)");
    Icon::registerGlyph("utm-sf-box",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><path d="M8 1.8L13.6 4.8V11.2L8 14.2L2.4 11.2V4.8L8 1.8Z" fill="none" stroke="#000" stroke-width="1.3" stroke-linejoin="round"/><path d="M2.4 4.8L8 7.8L13.6 4.8M8 7.8V14.2" fill="none" stroke="#000" stroke-width="1.2"/></svg>)");
    Icon::registerGlyph("utm-sf-keyboard",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><rect x="1.6" y="3.8" width="12.8" height="8.4" rx="1.5" fill="none" stroke="#000" stroke-width="1.3"/><path d="M4.0 6.4H5.0M6.6 6.4H7.6M9.2 6.4H10.2M11.4 6.4H12.2M4.0 8.4H5.2M7.0 8.4H9.0M10.8 8.4H12.0M5.0 10.3H11.0" stroke="#000" stroke-width="1.2" stroke-linecap="round"/></svg>)");
    Icon::registerGlyph("utm-sf-speaker",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><path d="M2.5 6.2H5.0L8.4 3.4V12.6L5.0 9.8H2.5V6.2Z" fill="none" stroke="#000" stroke-width="1.3" stroke-linejoin="round"/><path d="M10.6 5.6A3.4 3.4 0 0 1 10.6 10.4M12.3 3.9A5.8 5.8 0 0 1 12.3 12.1" fill="none" stroke="#000" stroke-width="1.3" stroke-linecap="round"/></svg>)");
    Icon::registerGlyph("utm-sf-terminal",
        R"(<svg viewBox="0 0 16 16" xmlns="http://www.w3.org/2000/svg"><rect x="1.8" y="2.6" width="12.4" height="10.8" rx="1.6" fill="none" stroke="#000" stroke-width="1.3"/><path d="M4.2 6.0L6.6 8.0L4.2 10.0M7.8 10.2H11.2" fill="none" stroke="#000" stroke-width="1.3" stroke-linecap="round" stroke-linejoin="round"/></svg>)");
    Icon::registerGlyph("utm-sf-chevron-down",
        R"(<svg viewBox="0 0 12 12" xmlns="http://www.w3.org/2000/svg"><path d="M2.5 4.4L6.0 7.9L9.5 4.4" fill="none" stroke="#000" stroke-width="1.4" stroke-linecap="round" stroke-linejoin="round"/></svg>)");
}

inline std::string formatBytesSize(uint64_t bytes)
{
    char buf[48];
    double gib = double(bytes) / (1024.0 * 1024.0 * 1024.0);
    if (gib >= 1.0) {
        std::snprintf(buf, sizeof(buf), "%.1f GiB", gib);
        return buf;
    }
    double mib = double(bytes) / (1024.0 * 1024.0);
    std::snprintf(buf, sizeof(buf), "%.0f MiB", mib);
    return buf;
}

inline std::string formatMemoryMib(int mib)
{
    if (mib >= 1024 && (mib % 1024 == 0))
        return std::to_string(mib / 1024) + " GiB (" + std::to_string(mib) + " MiB)";
    if (mib >= 1024) {
        char buf[48];
        std::snprintf(buf, sizeof(buf), "%.1f GiB (%d MiB)", mib / 1024.0, mib);
        return buf;
    }
    return std::to_string(mib) + " MiB";
}

// Cutefish-style rounded card grouping rows with subtle dividers.
class SectionCard : public cutefish::ui::Column
{
public:
    SectionCard()
    {
        setSpacing(0);
        setMargins({0, 2, 0, 2});
        setLayoutHints({.fillWidth = true});
    }

protected:
    void paint(cutefish::ui::Painter& painter) override
    {
        using namespace cutefish::ui;
        const Theme& theme = Theme::current();
        Color cardBg = theme.darkMode ? theme.secondBackground : Color::rgb(0xFFFFFF);
        Color border = theme.text.withAlpha(theme.darkMode ? 0.10 : 0.07);
        painter.drawRoundedRect(localRect(), {theme.mediumRadius, 0, Corners::Continuous},
                                cardBg, 1, border);

        const auto& kids = children();
        for (size_t i = 0; i + 1 < kids.size(); ++i) {
            if (!kids[i]->isVisible() || !kids[i + 1]->isVisible())
                continue;
            double y = kids[i]->geometry().bottom();
            painter.drawHorizontalLine(16, y, std::max(0.0, geometry().width - 32),
                                       theme.text.withAlpha(0.06));
        }
    }
};

// Key-value or form control row inside a SectionCard.
class FormRow : public cutefish::ui::Row
{
public:
    FormRow(const std::string& title, const std::string& subtitle = {})
    {
        using namespace cutefish::ui;
        setSpacing(12);
        setMargins({16, 10, 16, 10});
        setLayoutHints({.fillWidth = true, .minimumHeight = subtitle.empty() ? 44.0 : 54.0});

        auto* left = addChild<Column>();
        left->setSpacing(2);
        left->setLayoutHints({.fillWidth = true, .alignment = Alignment::Center});

        m_title = left->addChild<Label>(title);
        m_title->setWeight(500);

        if (!subtitle.empty()) {
            m_subtitle = left->addChild<Label>(subtitle);
            m_subtitle->setFontSize(11);
            m_subtitle->setColor(ColorRecipe(Theme::current().disabledText));
            m_subtitle->setElide(Label::Elide::Right);
        }
    }

    cutefish::ui::Label* titleLabel() const { return m_title; }
    cutefish::ui::Label* subtitleLabel() const { return m_subtitle; }

private:
    cutefish::ui::Label* m_title = nullptr;
    cutefish::ui::Label* m_subtitle = nullptr;
};

// Coloured pill badge indicating VM state.
class StatusBadge : public cutefish::ui::View
{
public:
    StatusBadge()
    {
        m_label = addChild<cutefish::ui::Label>("Stopped");
        m_label->setFontSize(11);
        m_label->setWeight(600);
        m_label->setVerticallyCentered(true);
        setState(VMState::Stopped);
    }

    void setState(VMState st)
    {
        using namespace cutefish::ui;
        m_state = st;
        m_label->setText(std::string(vmStateLabel(st)));

        Color dotColor = Theme::current().disabledText;
        if (st == VMState::Started)
            dotColor = accent::green;
        else if (st == VMState::Paused || st == VMState::Pausing || st == VMState::Saving)
            dotColor = accent::orange;
        else if (st == VMState::Starting || st == VMState::Resuming || st == VMState::Restoring)
            dotColor = accent::blue;
        else if (st == VMState::Error)
            dotColor = accent::red;

        m_dotColor = dotColor;
        m_label->setColor(ColorRecipe(st == VMState::Stopped ? Theme::current().disabledText : dotColor));
        requestLayout();
        requestPaint();
    }

    cutefish::ui::SizeF sizeHint() const override
    {
        auto sz = m_label->sizeHint();
        return {sz.width + 26, 22};
    }

protected:
    void layout() override
    {
        m_label->setGeometry({18, 0, std::max(0.0, geometry().width - 24), geometry().height});
    }

    void paint(cutefish::ui::Painter& painter) override
    {
        using namespace cutefish::ui;
        Color bg = (m_state == VMState::Stopped)
            ? Theme::current().text.withAlpha(0.07)
            : m_dotColor.withAlpha(0.15);
        painter.fillRoundedRect(localRect(), geometry().height / 2.0, bg);
        double dy = (geometry().height - 7.0) / 2.0;
        painter.fillEllipse({8, dy, 7, 7}, m_dotColor);
    }

private:
    VMState m_state = VMState::Stopped;
    cutefish::ui::Color m_dotColor;
    cutefish::ui::Label* m_label = nullptr;
};

// Renders UTM's OS PNG icon with optional rounded backing, or fallback glyph.
class OsAvatarView : public cutefish::ui::View
{
public:
    explicit OsAvatarView(double side = 40, bool framed = true)
        : m_side(side)
        , m_framed(framed)
    {
        m_fallback = addChild<cutefish::ui::Icon>("utm-sf-desktop", side * (framed ? 0.55 : 0.72));
    }

    void setIconFile(const std::string& path)
    {
        if (m_path == path)
            return;
        m_path = path;
        m_image = path.empty() ? cutefish::ui::Image() : cutefish::ui::Image::fromFile(path);
        m_fallback->setVisible(m_image.isNull());
        requestPaint();
    }

    cutefish::ui::SizeF sizeHint() const override { return {m_side, m_side}; }

protected:
    void layout() override
    {
        double g = m_side * (m_framed ? 0.55 : 0.72);
        m_fallback->setGeometry({(geometry().width - g) / 2, (geometry().height - g) / 2, g, g});
    }

    void paint(cutefish::ui::Painter& painter) override
    {
        using namespace cutefish::ui;
        const Theme& theme = Theme::current();
        if (m_framed) {
            double rad = std::min(10.0, m_side * 0.24);
            painter.fillRoundedRect(localRect(), rad,
                                    theme.darkMode ? theme.text.withAlpha(0.08) : theme.text.withAlpha(0.05));
        }
        if (!m_image.isNull()) {
            double pad = m_framed ? std::max(3.0, m_side * 0.10) : 1.0;
            RectF dst{pad, pad, std::max(1.0, geometry().width - 2 * pad), std::max(1.0, geometry().height - 2 * pad)};
            double imgAspect = double(m_image.width()) / double(std::max(1, m_image.height()));
            double boxAspect = dst.width / dst.height;
            RectF fit = dst;
            if (imgAspect > boxAspect) {
                fit.height = dst.width / imgAspect;
                fit.y += (dst.height - fit.height) / 2.0;
            } else {
                fit.width = dst.height * imgAspect;
                fit.x += (dst.width - fit.width) / 2.0;
            }
            painter.drawImage(m_image, fit);
        }
    }

private:
    double m_side;
    bool m_framed = true;
    std::string m_path;
    cutefish::ui::Image m_image;
    cutefish::ui::Icon* m_fallback = nullptr;
};

// macOS UTM Welcome Tile Button (164 x 136 rounded square with 46px circle icon over 2-line centered label)
class MacTileButton : public cutefish::ui::View
{
public:
    MacTileButton(const std::string& glyph, const std::string& title, double w = 166, double h = 138)
        : m_w(w)
        , m_h(h)
    {
        using namespace cutefish::ui;
        m_icon = addChild<Icon>(glyph, 44);
        m_label = addChild<Label>(title);
        m_label->setFontSize(12);
        m_label->setWeight(500);
        m_label->setWrap(true);
        m_label->setTextAlignment(Label::TextAlignment::Center);
        setTracksHover(true);
    }

    cutefish::ui::SizeF sizeHint() const override { return {m_w, m_h}; }
    bool acceptsPointer() const override { return true; }
    bool acceptsFocus() const override { return true; }

    std::function<void()> onClicked;

protected:
    void layout() override
    {
        double w = geometry().width;
        double h = geometry().height;
        m_icon->setGeometry({(w - 44) / 2.0, 22, 44, 44});
        m_label->setGeometry({14, 76, std::max(0.0, w - 28), std::max(0.0, h - 86)});
    }

    void hoverChanged() override { requestPaint(); }
    void pointerPress(const cutefish::ui::PointerEvent&) override
    {
        m_pressed = true;
        requestPaint();
    }
    void pointerRelease(const cutefish::ui::PointerEvent& ev) override
    {
        bool was = m_pressed;
        m_pressed = false;
        requestPaint();
        if (was && localRect().contains(ev.position) && isEnabled() && onClicked)
            onClicked();
    }

    void paint(cutefish::ui::Painter& painter) override
    {
        using namespace cutefish::ui;
        const Theme& theme = Theme::current();
        m_icon->setColor(ColorRecipe(theme.highlight));
        m_label->setColor(ColorRecipe(theme.text));

        Color bg = theme.darkMode
            ? (m_pressed ? theme.text.withAlpha(0.14) : (isHovered() ? theme.text.withAlpha(0.10) : theme.secondBackground))
            : (m_pressed ? Color::rgb(0xEAECEF) : (isHovered() ? Color::rgb(0xF5F6F8) : Color::rgb(0xFFFFFF)));
        Color border = theme.text.withAlpha(isHovered() ? 0.16 : 0.09);
        painter.drawRoundedRect(localRect(), {12, 0, Corners::Continuous}, bg, 1, border);
    }

private:
    double m_w;
    double m_h;
    bool m_pressed = false;
    cutefish::ui::Icon* m_icon = nullptr;
    cutefish::ui::Label* m_label = nullptr;
};

// macOS UTM 16:9 Preview Monitor with large centered circular Play button (VMDetailsView Screenshot)
class MacPreviewMonitorView : public cutefish::ui::View
{
public:
    MacPreviewMonitorView()
    {
        setTracksHover(true);
    }

    void setVirtualMachine(VMInstance* vm)
    {
        m_vm = vm;
        requestPaint();
    }

    cutefish::ui::SizeF sizeHint() const override { return {520, 236}; }
    bool acceptsPointer() const override { return true; }

    std::function<void()> onActivateRequested;

protected:
    void hoverChanged() override { requestPaint(); }
    void pointerMove(const cutefish::ui::PointerEvent& ev) override
    {
        updateCircleHover(ev.position);
    }
    void hoverMove(const cutefish::ui::PointerEvent& ev) override
    {
        updateCircleHover(ev.position);
    }
    void pointerPress(const cutefish::ui::PointerEvent& ev) override
    {
        if (ev.button == cutefish::ui::MouseButton::Left) {
            m_pressed = true;
            requestPaint();
        }
    }
    void pointerRelease(const cutefish::ui::PointerEvent& ev) override
    {
        bool was = m_pressed;
        m_pressed = false;
        requestPaint();
        if (was && ev.button == cutefish::ui::MouseButton::Left && localRect().contains(ev.position)) {
            if (onActivateRequested)
                onActivateRequested();
        }
    }

    void paint(cutefish::ui::Painter& painter) override
    {
        using namespace cutefish::ui;
        const Theme& theme = Theme::current();
        RectF bounds = localRect();

        // macOS UTM blended dark matte backdrop (#2B2A2E in light, #1A1B1F in dark)
        Color screenBg = theme.darkMode ? Color::rgb(0x191A1F) : Color::rgb(0x2C2B30);
        painter.fillRect(bounds, screenBg);

        if (m_vm && !m_vm->displayImage().isNull()) {
            const Image& img = m_vm->displayImage();
            double srcAspect = double(img.width()) / double(std::max(1, img.height()));
            double dstAspect = bounds.width / std::max(1.0, bounds.height);
            RectF fit = bounds;
            if (srcAspect > dstAspect) {
                fit.height = bounds.width / srcAspect;
                fit.y = (bounds.height - fit.height) / 2.0;
            } else {
                fit.width = bounds.height * srcAspect;
                fit.x = (bounds.width - fit.width) / 2.0;
            }
            painter.save();
            painter.multiplyOpacity(m_vm->state() == VMState::Started ? 0.85 : 0.45);
            painter.drawImage(img, fit);
            painter.restore();
        }

        // Centered 78px circular play.circle.fill button (matching macOS UTM's 96pt SF Symbol)
        double diam = 78.0;
        RectF circle{(bounds.width - diam) / 2.0, (bounds.height - diam) / 2.0, diam, diam};
        bool running = m_vm && m_vm->state() == VMState::Started;

        painter.drawShadow(circle, diam / 2.0, 8.0, Color::rgb(0x000000).withAlpha(0.35), {0, 3});

        double circleAlpha = m_pressed ? 0.78 : ((m_circleHovered || isHovered()) ? 0.96 : 0.86);
        Color circleFill = running
            ? accent::green.withAlpha(circleAlpha)
            : Color::rgb(0xF5F6F8).withAlpha(circleAlpha);
        painter.fillEllipse(circle, circleFill);

        // Crisp centered play triangle (or display/window icon if already running)
        double cx = bounds.width / 2.0;
        double cy = bounds.height / 2.0;
        Path tri;
        if (running) {
            // Pause/active bars or play-to-focus triangle in white
            tri.moveTo({cx - 9, cy - 14});
            tri.lineTo({cx + 15, cy});
            tri.lineTo({cx - 9, cy + 14});
            tri.close();
            painter.fillPath(tri, Color::rgb(0xFFFFFF));
        } else {
            tri.moveTo({cx - 9, cy - 15});
            tri.lineTo({cx + 16, cy});
            tri.lineTo({cx - 9, cy + 15});
            tri.close();
            painter.fillPath(tri, Color::rgb(0x232429));
        }

        painter.drawHorizontalLine(0, bounds.height - 1, bounds.width, theme.text.withAlpha(0.12));
    }

private:
    void updateCircleHover(cutefish::ui::PointF pos)
    {
        double dx = pos.x - geometry().width / 2.0;
        double dy = pos.y - geometry().height / 2.0;
        bool inside = (dx * dx + dy * dy) <= (42.0 * 42.0);
        if (m_circleHovered != inside) {
            m_circleHovered = inside;
            requestPaint();
        }
    }

    VMInstance* m_vm = nullptr;
    bool m_circleHovered = false;
    bool m_pressed = false;
};

// Clean borderless macOS UTM Details key-value row: [ 16px Icon  Bold Label ........ Muted Value ]
class MacDetailRow : public cutefish::ui::Row
{
public:
    MacDetailRow(const std::string& glyph, const std::string& label, const std::string& value)
    {
        using namespace cutefish::ui;
        setSpacing(10);
        setMargins({0, 3, 0, 3});
        setLayoutHints({.fillWidth = true, .minimumHeight = 26});

        auto* icon = addChild<Icon>(glyph, 16);
        icon->setColor(ColorRecipe(Theme::current().text));
        icon->setLayoutHints({.alignment = Alignment::Center});

        auto* k = addChild<Label>(label);
        k->setWeight(600);
        k->setVerticallyCentered(true);

        addStretch(1);

        m_val = addChild<Label>(value);
        m_val->setColor(ColorRecipe(Theme::current().disabledText));
        m_val->setElide(Label::Elide::Right);
        m_val->setVerticallyCentered(true);
    }

    cutefish::ui::Label* valueLabel() const { return m_val; }

private:
    cutefish::ui::Label* m_val = nullptr;
};

// Inline macOS UTM Removable Drive / Shared Directory menu link button: [ Icon  Label  ▾ ]
class MacInlineMenuButton : public cutefish::ui::View
{
public:
    MacInlineMenuButton(const std::string& glyph, const std::string& text)
    {
        using namespace cutefish::ui;
        m_icon = addChild<Icon>(glyph, 16);
        m_label = addChild<Label>(text);
        m_label->setWeight(600);
        m_label->setVerticallyCentered(true);
        m_chevron = addChild<Icon>("utm-sf-chevron-down", 10);
        setTracksHover(true);
    }

    cutefish::ui::SizeF sizeHint() const override
    {
        auto lsz = m_label->sizeHint();
        return {16 + 8 + lsz.width + 8 + 10 + 14, 28};
    }

    bool acceptsPointer() const override { return true; }
    std::function<void()> onClicked;

protected:
    void layout() override
    {
        double h = geometry().height;
        auto lsz = m_label->sizeHint();
        m_icon->setGeometry({6, (h - 16) / 2.0, 16, 16});
        m_label->setGeometry({28, 0, lsz.width + 2, h});
        m_chevron->setGeometry({32 + lsz.width + 4, (h - 10) / 2.0, 10, 10});
    }

    void hoverChanged() override { requestPaint(); }
    void pointerPress(const cutefish::ui::PointerEvent&) override
    {
        m_pressed = true;
        requestPaint();
    }
    void pointerRelease(const cutefish::ui::PointerEvent& ev) override
    {
        bool was = m_pressed;
        m_pressed = false;
        requestPaint();
        if (was && localRect().contains(ev.position) && isEnabled() && onClicked)
            onClicked();
    }

    void paint(cutefish::ui::Painter& painter) override
    {
        using namespace cutefish::ui;
        const Theme& theme = Theme::current();
        m_icon->setColor(ColorRecipe(theme.text));
        m_label->setColor(ColorRecipe(theme.text));
        m_chevron->setColor(ColorRecipe(theme.disabledText));

        if (m_pressed || isHovered()) {
            painter.fillRoundedRect(localRect(), 6,
                                    theme.text.withAlpha(m_pressed ? 0.12 : 0.06));
        }
    }

private:
    bool m_pressed = false;
    cutefish::ui::Icon* m_icon = nullptr;
    cutefish::ui::Label* m_label = nullptr;
    cutefish::ui::Icon* m_chevron = nullptr;
};

// Action button with glyph + label and optional primary/accent color.
class ActionPillButton : public cutefish::ui::View
{
public:
    ActionPillButton(const std::string& glyph, const std::string& text, bool primary = false)
        : m_primary(primary)
    {
        using namespace cutefish::ui;
        m_icon = addChild<Icon>(glyph, 14);
        m_label = addChild<Label>(text);
        m_label->setWeight(600);
        m_label->setVerticallyCentered(true);
        setTracksHover(true);
        updateAppearance();
    }

    void setTextAndGlyph(const std::string& text, const std::string& glyph)
    {
        m_label->setText(text);
        m_icon->setIconName(glyph);
        requestLayout();
        requestPaint();
    }

    void setAccentColor(std::optional<cutefish::ui::Color> custom)
    {
        m_customAccent = custom;
        updateAppearance();
        requestPaint();
    }

    void setPrimary(bool primary)
    {
        m_primary = primary;
        updateAppearance();
        requestPaint();
    }

    cutefish::ui::SizeF sizeHint() const override
    {
        auto lsz = m_label->sizeHint();
        bool hasText = !m_label->text().empty();
        double w = hasText ? (14 + 8 + lsz.width + 24) : 34;
        return {w, 32};
    }

    bool acceptsPointer() const override { return true; }
    bool acceptsFocus() const override { return true; }

    std::function<void()> onClicked;

protected:
    void layout() override
    {
        double h = geometry().height;
        if (m_label->text().empty()) {
            m_icon->setGeometry({(geometry().width - 14) / 2, (h - 14) / 2, 14, 14});
            m_label->setGeometry({0, 0, 0, 0});
        } else {
            m_icon->setGeometry({12, (h - 14) / 2, 14, 14});
            m_label->setGeometry({33, 0, std::max(0.0, geometry().width - 44), h});
        }
    }

    void enabledChanged() override
    {
        updateAppearance();
        requestPaint();
    }

    void hoverChanged() override { requestPaint(); }

    void pointerPress(const cutefish::ui::PointerEvent&) override
    {
        m_pressed = true;
        requestPaint();
    }

    void pointerRelease(const cutefish::ui::PointerEvent& ev) override
    {
        bool wasPressed = m_pressed;
        m_pressed = false;
        requestPaint();
        if (wasPressed && localRect().contains(ev.position) && isEnabled() && onClicked)
            onClicked();
    }

    void paint(cutefish::ui::Painter& painter) override
    {
        using namespace cutefish::ui;
        const Theme& theme = Theme::current();
        updateAppearance();

        Color base;
        if (m_primary || m_customAccent.has_value()) {
            base = m_customAccent.value_or(theme.highlight);
            if (!isEnabled())
                base = base.withAlpha(0.40);
            else if (m_pressed)
                base = base.withAlpha(0.82);
            else if (isHovered())
                base = base.withAlpha(0.92);
        } else {
            double alpha = m_pressed ? 0.16 : (isHovered() ? 0.10 : 0.06);
            if (!isEnabled())
                alpha = 0.03;
            base = theme.text.withAlpha(alpha);
        }
        painter.fillRoundedRect(localRect(), theme.smallRadius, base);
    }

private:
    void updateAppearance()
    {
        using namespace cutefish::ui;
        if (m_primary || m_customAccent.has_value()) {
            Color fg = Color::rgb(0xFFFFFF);
            if (!isEnabled())
                fg = fg.withAlpha(0.7);
            m_icon->setColor(ColorRecipe(fg));
            m_label->setColor(ColorRecipe(fg));
        } else {
            Color fg = isEnabled() ? Theme::current().text : Theme::current().disabledText;
            m_icon->setColor(ColorRecipe(fg));
            m_label->setColor(ColorRecipe(fg));
        }
    }

    bool m_primary = false;
    bool m_pressed = false;
    std::optional<cutefish::ui::Color> m_customAccent;
    cutefish::ui::Icon* m_icon = nullptr;
    cutefish::ui::Label* m_label = nullptr;
};

// Solid/frosted wrapper around a WindowHeader in fullscreen mode.
// Covers both the compositor's revealed Global Menu strip (0 .. topInset)
// and the 46px UTM toolbar (topInset .. topInset + barHeight) so the
// translucent Global Menu has a solid, legible theme backing in fullscreen.
class FloatingHeaderContainer : public cutefish::ui::View
{
public:
    explicit FloatingHeaderContainer(double barHeight = 46)
        : m_barHeight(barHeight)
    {
    }

    void setFloatingGlass(bool glass)
    {
        if (m_glass == glass)
            return;
        m_glass = glass;
        setLayered(glass);
        requestLayout();
        requestPaint();
    }

    void setTopInset(double inset)
    {
        if (m_topInset == inset)
            return;
        m_topInset = inset;
        requestLayout();
        requestPaint();
    }

    void setBarHeight(double barHeight)
    {
        if (m_barHeight == barHeight)
            return;
        m_barHeight = barHeight;
        requestLayout();
        requestPaint();
    }

    double barHeight() const { return m_barHeight; }
    double topInset() const { return m_topInset; }
    double totalHeight() const { return m_topInset + m_barHeight; }

    cutefish::ui::SizeF sizeHint() const override { return {0, totalHeight()}; }

protected:
    void layout() override
    {
        double y = m_glass ? m_topInset : 0.0;
        for (const auto& child : children())
            child->setGeometry({0, y, geometry().width, m_barHeight});
    }

    void paint(cutefish::ui::Painter& painter) override
    {
        if (!m_glass)
            return;
        using namespace cutefish::ui;
        const Theme& theme = Theme::current();
        if (m_topInset > 0) {
            // macOS-style solid menu bar strip above the window toolbar
            Color menuStrip = theme.darkMode
                ? Color::rgb(0x141519)
                : Color::rgb(0xDFE2E7);
            painter.fillRect({0, 0, geometry().width, m_topInset}, menuStrip);
        }
        Color toolbarBg = theme.darkMode
            ? Color::rgb(0x26282E)
            : Color::rgb(0xECECEE);
        painter.fillRect({0, m_topInset, geometry().width, std::max(0.0, geometry().height - m_topInset)}, toolbarBg);
        if (m_topInset > 0) {
            painter.drawHorizontalLine(0, m_topInset, geometry().width,
                                       theme.text.withAlpha(0.12));
        }
        painter.drawHorizontalLine(0, geometry().height - 1, geometry().width,
                                   theme.text.withAlpha(0.16));
    }

private:
    double m_barHeight;
    double m_topInset = 0;
    bool m_glass = false;
};

// Coordinates normal docked WindowHeader vs. macOS/Cutefish edge-to-edge fullscreen
// where the content fills 100% of the screen and the header slides down underneath
// Cutefish OS's Global Menu when revealed.
class FullScreenShellView : public cutefish::ui::View
{
public:
    static constexpr int kRevealDwellMs = 200;
    static constexpr int kRevealSlideMs = 200;

    FullScreenShellView(cutefish::ui::Window* window,
                        std::unique_ptr<cutefish::ui::View> headerView,
                        std::unique_ptr<cutefish::ui::View> bodyView,
                        double headerHeight = 46)
        : m_win(window)
        , m_headerHeight(headerHeight)
    {
        setTracksHover(true);

        // Body is added first so the floating header paints above it
        m_body = bodyView.get();
        addChild(std::move(bodyView));

        m_headerBar = addChild<FloatingHeaderContainer>(headerHeight);
        m_headerBar->setName("shell:header-bar");
        m_headerBar->addChild(std::move(headerView));

        m_anim = std::make_unique<cutefish::ui::Animation>(m_win);
        m_anim->setEasing(cutefish::ui::Animation::Easing::OutCubic);
        m_anim->onUpdate = [this](double t) {
            m_revealValue = m_animFrom + (m_animTo - m_animFrom) * t;
            requestLayout();
        };
        m_anim->onFinished = [this] {
            m_revealValue = m_animTo;
            requestLayout();
        };

        m_dwellTimer.setSingleShot(true);
        m_dwellTimer.setInterval(std::chrono::milliseconds(kRevealDwellMs));
        m_dwellTimer.onTimeout = [this] {
            if (!m_fullScreen)
                return;
            m_headerBar->setTopInset(m_panelOffset);
            if (m_win && m_panelOffset > 0) {
                m_win->setFullScreenBars(static_cast<int>(m_panelOffset + m_headerHeight), false);
            }
            animateReveal(1.0, m_pendingSlideMs);
        };

        if (m_win) {
            m_win->setFullScreenBars(static_cast<int>(m_headerHeight), false);
            m_win->setFullScreenRevealHandler([this](int offset, int durationMs) {
                if (!m_fullScreen)
                    return;
                m_compositorManaged = true;
                int slideMs = durationMs > 0 ? durationMs : kRevealSlideMs;
                if (offset > 0) {
                    m_panelOffset = static_cast<double>(offset);
                    m_pendingSlideMs = slideMs;
                    if (m_revealValue > 0.02 || m_animTo > 0.5) {
                        // Already visible or sliding open: keep open immediately
                        m_dwellTimer.stop();
                        m_headerBar->setTopInset(m_panelOffset);
                        m_win->setFullScreenBars(offset + static_cast<int>(m_headerHeight), false);
                        animateReveal(1.0, slideMs);
                    } else if (!m_dwellTimer.isActive()) {
                        // Require 200ms dwell at top edge (like macOS) to avoid accidental triggers
                        m_dwellTimer.start();
                    }
                } else {
                    m_dwellTimer.stop();
                    if (!m_holdReveal) {
                        m_win->setFullScreenBars(static_cast<int>(m_headerHeight), false);
                        animateReveal(0.0, slideMs);
                    }
                }
            });
        }
    }

    void setFullScreenMode(bool fullScreen)
    {
        if (m_fullScreen == fullScreen)
            return;
        m_fullScreen = fullScreen;
        m_dwellTimer.stop();
        m_anim->stop();
        m_panelOffset = 0;
        m_compositorManaged = false;
        m_revealValue = fullScreen ? 0.0 : 1.0;
        m_animFrom = m_revealValue;
        m_animTo = m_revealValue;
        m_headerBar->setTopInset(0);
        m_headerBar->setFloatingGlass(fullScreen);
        if (m_win)
            m_win->setFullScreenBars(static_cast<int>(m_headerHeight), false);
        requestLayout();
        requestPaint();
    }

    bool isFullScreenMode() const { return m_fullScreen; }
    bool isHeaderRevealed() const { return !m_fullScreen || m_revealValue > 0.01; }

    void setHeaderHeight(double height)
    {
        if (m_headerHeight == height)
            return;
        m_headerHeight = height;
        m_headerBar->setBarHeight(height);
        if (m_win) {
            int bars = static_cast<int>(m_headerHeight) +
                       (m_fullScreen && m_revealValue > 0.5 ? static_cast<int>(m_panelOffset) : 0);
            m_win->setFullScreenBars(bars, false);
        }
        requestLayout();
        requestPaint();
    }

    // Holds the fullscreen toolbar open while a toolbar popup menu is active.
    void setHoldReveal(bool hold)
    {
        m_holdReveal = hold;
        if (m_fullScreen && hold && m_animTo < 0.5) {
            m_dwellTimer.stop();
            animateReveal(1.0, 120);
        }
    }

    void setRevealedManual(bool reveal, int durationMs = kRevealSlideMs)
    {
        if (!m_fullScreen)
            return;
        m_dwellTimer.stop();
        animateReveal(reveal ? 1.0 : 0.0, durationMs);
    }

protected:
    void layout() override
    {
        double w = geometry().width;
        double h = geometry().height;

        if (!m_fullScreen) {
            m_headerBar->setVisible(true);
            m_headerBar->setGeometry({0, 0, w, m_headerHeight});
            m_body->setGeometry({0, m_headerHeight, w, std::max(0.0, h - m_headerHeight)});
            return;
        }

        // Fullscreen: body occupies 100% of screen edge-to-edge without margins or borders
        m_body->setGeometry({0, 0, w, h});

        double barTotalH = m_headerBar->totalHeight();
        if (m_revealValue <= 0.005) {
            m_headerBar->setVisible(false);
            m_headerBar->setGeometry({0, -barTotalH, w, barTotalH});
        } else {
            m_headerBar->setVisible(true);
            double curY = -barTotalH * (1.0 - m_revealValue);
            m_headerBar->setGeometry({0, curY, w, barTotalH});
        }
    }

    void hoverMove(const cutefish::ui::PointerEvent& ev) override
    {
        if (m_fullScreen && m_dwellTimer.isActive() && ev.position.y > 8.0) {
            // Pointer moved away from the top edge before the 200ms dwell completed
            m_dwellTimer.stop();
        }
        if (!m_fullScreen || m_compositorManaged)
            return;
        // Fallback top-edge reveal (200ms dwell + 200ms ease-out slide, matching macOS)
        if (ev.position.y <= 3.0 && m_animTo < 0.5) {
            m_pendingSlideMs = kRevealSlideMs;
            if (!m_dwellTimer.isActive())
                m_dwellTimer.start();
        } else if (!m_holdReveal && ev.position.y > (m_panelOffset + m_headerHeight + 14.0) && m_animTo > 0.5) {
            m_dwellTimer.stop();
            animateReveal(0.0, kRevealSlideMs);
        }
    }

private:
    void animateReveal(double target, int durationMs)
    {
        m_animTo = target;
        if (durationMs <= 0) {
            m_anim->stop();
            m_revealValue = target;
            requestLayout();
            return;
        }
        m_animFrom = m_revealValue;
        m_anim->stop();
        m_anim->setDuration(std::chrono::milliseconds(durationMs));
        m_anim->start();
    }

    cutefish::ui::Window* m_win = nullptr;
    cutefish::ui::View* m_body = nullptr;
    FloatingHeaderContainer* m_headerBar = nullptr;
    std::unique_ptr<cutefish::ui::Animation> m_anim;
    cutefish::base::Timer m_dwellTimer;

    double m_headerHeight = 46;
    int m_pendingSlideMs = kRevealSlideMs;
    bool m_fullScreen = false;
    bool m_compositorManaged = false;
    bool m_holdReveal = false;
    double m_panelOffset = 0;
    double m_revealValue = 1.0;
    double m_animFrom = 1.0;
    double m_animTo = 1.0;
};

} // namespace utm::ui_ext
