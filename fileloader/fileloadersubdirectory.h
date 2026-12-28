#ifndef FILELOADERSUBDIRECTORY_H
#define FILELOADERSUBDIRECTORY_H

#include "fileloaderdirectory.h"

class FileLoaderSubDirectory : public FileLoaderDirectory
{
public:
    FileLoaderSubDirectory(QObject *parent, QString path);
};

#endif // FILELOADERSUBDIRECTORY_H
