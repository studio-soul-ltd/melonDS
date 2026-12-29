/*
    Duotone: a file a test lets nobody replace, so a save goes over it in place (GPL-3.0, same as melonDS).
*/
#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>

#ifdef _WIN32
#include <windows.h>
#endif

// A file that can be written but not replaced: a folder that takes no new file (Unix), a file another
// program holds open (Windows)
class NotReplaceable
{
public:
    NotReplaceable(const QString& file) : path(file), folder(QFileInfo(file).absolutePath())
    {
#ifdef _WIN32
        held = CreateFileW(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(file).utf16()), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
#else
        QFile::setPermissions(folder, QFile::ReadOwner | QFile::ExeOwner);
#endif
    }
    ~NotReplaceable()
    {
#ifdef _WIN32
        CloseHandle(held);
#else
        QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
#endif
    }
private:
    QString path, folder;
#ifdef _WIN32
    HANDLE held;
#endif
};
