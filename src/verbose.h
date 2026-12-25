// Whether the log is to tell what each hook sees and does.
#pragma once

#include <atomic>

namespace SkillTree {

inline std::atomic<bool> g_verbose{true};

}
