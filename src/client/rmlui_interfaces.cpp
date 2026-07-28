#include "rmlui_interfaces.hpp"

#include "client_log.hpp"

#include <fstream>
#include <new>
#include <sstream>
#include <string>

namespace omp_plus::client
{
namespace
{
const char* logTypeName(Rml::Log::Type type)
{
    switch (type)
    {
    case Rml::Log::LT_ALWAYS:
        return "always";
    case Rml::Log::LT_ERROR:
        return "error";
    case Rml::Log::LT_ASSERT:
        return "assert";
    case Rml::Log::LT_WARNING:
        return "warning";
    case Rml::Log::LT_INFO:
        return "info";
    case Rml::Log::LT_DEBUG:
        return "debug";
    default:
        return "unknown";
    }
}

std::ios_base::seekdir seekDirection(int origin)
{
    switch (origin)
    {
    case SEEK_CUR:
        return std::ios::cur;
    case SEEK_END:
        return std::ios::end;
    case SEEK_SET:
    default:
        return std::ios::beg;
    }
}
} // namespace

struct RmlUiFileInterface::OpenFile
{
    explicit OpenFile(const std::filesystem::path& path) : stream(path, std::ios::binary) {}

    std::ifstream stream;
    std::size_t length{};
};

double RmlUiSystemInterface::GetElapsedTime()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - startedAt_).count();
}

void RmlUiSystemInterface::JoinPath(Rml::String& translatedPath, const Rml::String& documentPath,
                                    const Rml::String& path)
{
    const std::filesystem::path resource{path};
    if (resource.is_absolute() || resource.has_root_name() || resource.has_root_directory())
    {
        translatedPath = path;
        return;
    }

    const std::filesystem::path document{documentPath};
    translatedPath = (document.parent_path() / resource).lexically_normal().generic_string();
}

bool RmlUiSystemInterface::LogMessage(Rml::Log::Type type, const Rml::String& message)
{
    std::ostringstream output;
    output << "RmlUi [" << logTypeName(type) << "]: " << message;
    ClientLog::instance().write(output.str());
    return true;
}

void RmlUiSystemInterface::SetMouseCursor(const Rml::String& cursorName)
{
    if (!window_ || !nativeCursorUpdatesEnabled_)
        return;

    const char* cursor = IDC_ARROW;
    if (cursorName == "pointer")
        cursor = IDC_HAND;
    else if (cursorName == "move")
        cursor = IDC_SIZEALL;
    else if (cursorName == "resize")
        cursor = IDC_SIZENWSE;
    else if (cursorName == "cross")
        cursor = IDC_CROSS;
    else if (cursorName == "text")
        cursor = IDC_IBEAM;
    else if (cursorName == "unavailable")
        cursor = IDC_NO;

    static_cast<void>(SetCursor(LoadCursorA(nullptr, cursor)));
}

void RmlUiSystemInterface::setWindow(HWND window)
{
    window_ = window;
}

void RmlUiSystemInterface::setNativeCursorUpdatesEnabled(bool enabled) noexcept
{
    nativeCursorUpdatesEnabled_ = enabled;
}

RmlUiFileInterface::RmlUiFileInterface(AssetStore store) : store_(std::move(store)) {}

Rml::FileHandle RmlUiFileInterface::Open(const Rml::String& path)
{
    const std::optional<std::filesystem::path> resolved = store_.resolve(path);
    if (!resolved)
    {
        ClientLog::instance().write("RmlUi rejected an asset path outside its root.");
        return {};
    }

    auto* file = new (std::nothrow) OpenFile(*resolved);
    if (!file || !file->stream)
    {
        delete file;
        return {};
    }

    file->stream.seekg(0, std::ios::end);
    const std::streampos length = file->stream.tellg();
    if (length < 0)
    {
        delete file;
        return {};
    }
    file->length = static_cast<std::size_t>(length);
    file->stream.seekg(0, std::ios::beg);
    return reinterpret_cast<Rml::FileHandle>(file);
}

void RmlUiFileInterface::Close(Rml::FileHandle file)
{
    delete reinterpret_cast<OpenFile*>(file);
}

std::size_t RmlUiFileInterface::Read(void* buffer, std::size_t size, Rml::FileHandle file)
{
    auto* opened = reinterpret_cast<OpenFile*>(file);
    if (!opened || !buffer || size == 0)
        return 0;

    opened->stream.read(static_cast<char*>(buffer), static_cast<std::streamsize>(size));
    return static_cast<std::size_t>(opened->stream.gcount());
}

bool RmlUiFileInterface::Seek(Rml::FileHandle file, long offset, int origin)
{
    auto* opened = reinterpret_cast<OpenFile*>(file);
    if (!opened)
        return false;

    opened->stream.clear();
    opened->stream.seekg(offset, seekDirection(origin));
    return static_cast<bool>(opened->stream);
}

std::size_t RmlUiFileInterface::Tell(Rml::FileHandle file)
{
    auto* opened = reinterpret_cast<OpenFile*>(file);
    if (!opened)
        return 0;

    const std::streampos position = opened->stream.tellg();
    return position < 0 ? 0 : static_cast<std::size_t>(position);
}

std::size_t RmlUiFileInterface::Length(Rml::FileHandle file)
{
    auto* opened = reinterpret_cast<OpenFile*>(file);
    return opened ? opened->length : 0;
}

const std::filesystem::path& RmlUiFileInterface::root() const
{
    return store_.root();
}
} // namespace omp_plus::client
