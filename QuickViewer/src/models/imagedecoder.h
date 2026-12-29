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
    ViewerProfile::Decode options;
    qvEnums::ShaderEffect effect;

    DirectoryImage readFile(const QString &path, const QString &name) const;
    ImageContent decode(const QString &path, QByteArray bytes, QSize viewport = {}) const;
};
