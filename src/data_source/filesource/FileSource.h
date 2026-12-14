#pragma once
#include "FileDescriptor.h"

#include <cstdint>
#include <span>
#include <filesystem>
#include <print>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdexcept>
#include <system_error>

class FileSource
{
public:

    explicit FileSource(const std::filesystem::path& filePath, bool pagingFlag = false)
    :   mapping_ { MAP_FAILED },
        mappingSize_ {}
    {
        const FileDescriptor file(open(filePath.c_str(), O_RDONLY | O_NONBLOCK));
        const int fd = file.get();

        if (fd == -1)
        {
            throw std::system_error(errno, std::system_category(), "Failed to open file");
        }

        struct stat fileInfo {};

        if (fstat(fd, &fileInfo) == -1)
        {
            const int error = errno;
            throw std::system_error(error, std::system_category(), "Failed to get file stats");
        }

        if (!S_ISREG(fileInfo.st_mode) || fileInfo.st_size <= 0)
        {
            throw std::runtime_error("Expected a non-empty regular file");
        }

        const auto fileSize = static_cast<std::size_t>(fileInfo.st_size);

        const int flags = MAP_PRIVATE | (pagingFlag ? MAP_POPULATE : 0);
        void* mapping = mmap(nullptr, fileSize, PROT_READ, flags, fd, 0);

        if (mapping == MAP_FAILED)
        {
            const int error = errno;
            throw std::system_error(error, std::system_category(), "Failed to map file");
        }

        mapping_ = mapping;
        mappingSize_ = fileSize;
    }

    FileSource(const FileSource& other) = delete;
    FileSource& operator=(const FileSource& other) = delete;
    FileSource(FileSource&& other) = delete;
    FileSource& operator=(FileSource&& other) = delete;

    ~FileSource()
    {
        if (mapping_ != MAP_FAILED) { munmap(mapping_, mappingSize_); }
    }

    [[nodiscard]] std::span<const std::byte> bytes() const noexcept
    {
        if (mapping_ == MAP_FAILED) { return {}; }
        return {static_cast<const std::byte*>(mapping_), mappingSize_};
    }

private:
    void* mapping_;
    std::size_t mappingSize_;
};