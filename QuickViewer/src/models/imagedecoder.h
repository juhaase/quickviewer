#pragma once

#include "imagecontent.h"
#include "viewerprofile.h"

// Keep the bytes only until the index worker confirms the displayed snapshot.
struct DirectoryImage {
    ImageContent page;
    QByteArray bytes;
};

// A job receives a copy with no reference to mutable viewer preferences.
struct ImageDecoder
{
    // Selected pixels precede visible refinements (+1), neighbors (0) and speculative fits (-1).
    static constexpr int displayPriority = 2;

    ViewerProfile::Decode options;
    RasterFilter filter;
    bool firstFrameOnly = false;

    DirectoryImage readFile(const QString &path, const QString &name) const;
    ImageContent decode(const QString &path, QByteArray bytes, QSize viewport = {}) const;
};
