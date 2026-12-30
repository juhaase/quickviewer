#pragma once

#include "qv_init.h"
#include <optional>

// All coordinates and scales refer to original image pixels, independent
// of decoder-side downsampling and the graphics backend.
struct PageLayout
{
    enum Alignment { Center, Left, Right };
    enum Part { Whole, FirstHalf, SecondHalf };
    struct Placement {
        QRect visible;
        QRect full;
        qreal scale;
        Alignment align;
        Part part;
        bool printSizeUnavailable = false;
    };

    QSize viewport;
    qvEnums::FitMode fit;
    qreal zoom;
    qreal loupe;
    bool dual;
    bool rightToLeft;
    bool splitWide;
    bool preventEnlargement;
    QSizeF screenPpi;
    // Predict the first visible window. The painter checks actual coverage.
    QPointF focus{0.5, 0.5};
    bool cursorFocus = false;

    struct Comparison {
        QSize left;
        QSize right;
        QSizeF referenceDpi;
        int gap;
        bool difference;
    };
    std::optional<Comparison> comparison;

    Placement place(QSize page, int index, int rotation, Part part, QSizeF imageDpi = {}) const;
    static qreal zoomStep(qreal scale, bool increase);

private:
    Placement placePanel(int index, int rotation) const;
};
