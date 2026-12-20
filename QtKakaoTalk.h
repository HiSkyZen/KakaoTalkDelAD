#pragma once
#include <windows.h>
namespace QtKakaoTalk {
    enum class Result { NotFound, Applied, Failed };
    Result HideOnce(DWORD uiPid);
}
