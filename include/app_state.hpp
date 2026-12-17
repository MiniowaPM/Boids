#pragma once

struct AppState
{
public:
    bool isPaused = false;
    bool resetRequested = false;
    bool titleDirty = true;
};