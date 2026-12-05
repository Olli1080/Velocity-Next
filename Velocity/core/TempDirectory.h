#ifndef VELOCITY_CORE_TEMPDIRECTORY_H
#define VELOCITY_CORE_TEMPDIRECTORY_H

// A directory of its own for a session's temporary files, removed with
// everything in it when the TempDirectory goes away. Close the files in it
// first: Windows cannot delete a file that is still open.

#include <filesystem>
#include <string>

class TempDirectory
{
public:
    // Creates "<prefix>-<random>" in `root` (empty: the system's temporary
    // directory). Throws std::string if no directory could be created.
    TempDirectory(const std::filesystem::path &root, const std::string &prefix);
    ~TempDirectory();

    TempDirectory(const TempDirectory &) = delete;
    TempDirectory &operator=(const TempDirectory &) = delete;

    const std::filesystem::path &path() const { return directory; }

    // A new name in the directory, as a UTF-8 path for FileIO and StfsPackage.
    std::string newFile();

private:
    std::filesystem::path directory;
    int nextName = 0;
};

// FileIO and StfsPackage take UTF-8 paths.
std::string Utf8Path(const std::filesystem::path &path);
std::filesystem::path PathFromUtf8(const std::string &path);

#endif // VELOCITY_CORE_TEMPDIRECTORY_H
