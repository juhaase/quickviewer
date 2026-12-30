#pragma once

#include "fileloaderdirectory.h"

namespace FileOperator {
enum class Mode { Copy, Move };
enum class Failure { None, Changed, InvalidFolder, SameFolder, FileError };

struct Transfer {
    Mode mode;
    QString source;
    QString folder;
    FileLoaderDirectory::Version expected;
};

struct Result {
    Failure failure;
    QString destination;
    QString error;
};

// Operates on a snapshot of the displayed file. Never consults the viewer
// or changes the page when the user has since navigated elsewhere.
Result transfer(const Transfer &request);
}
