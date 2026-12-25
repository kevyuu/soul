#include "app/app.h"

#include <cstdlib>

namespace soul::app
{
  void App::init_storage_path()
  {
    const char* data_home = std::getenv("XDG_DATA_HOME");
    if (data_home != nullptr && std::filesystem::path(data_home).is_absolute())
    {
      storage_path_ = Path(std::filesystem::path(data_home));
    } else
    {
      const char* home = std::getenv("HOME");
      if (home == nullptr || *home == '\0')
      {
        SOUL_PANIC("Set HOME or XDG_DATA_HOME for application storage");
        return;
      }
      storage_path_ = Path(std::filesystem::path(home) / ".local" / "share");
    }
    storage_path_ /= name_.cview();
    std::filesystem::create_directories(storage_path_);
  }
} // namespace soul::app
