#pragma once

#include "imagecontent.h"
#include "viewerprofile.h"

// Copy this value into a read job. A decoder never owns a loader, scene,
// application or mutable reference to the preferences.
struct ImageDecoder
{
    ViewerProfile::Decode options;
    qvEnums::ShaderEffect effect;

    ImageContent decode(const QString &path, QByteArray bytes, QSize viewport = {}) const;
};
