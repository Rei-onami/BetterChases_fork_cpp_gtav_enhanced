#include <windows.h>
#include "inc/main.h"
#include "data/cache.h"
#include "data/config.h"
#include "data/input.h"
#include "data/menu.h"
#include "data/notify.h"
#include "data/hud.h"
#include "data/wanted.h"
#include "data/witnesses.h"
#include "data/peds.h"
#include "data/chase.h"
#include "data/tactics.h"
#include "data/warrants.h"
// v0.4 Better Chases asi version (ScriptHookV, GTA V Enhanced)

namespace
{
    void RegisterActions()
    {
        static bool done = false;
        if (done) return;
        done = true;

        menu::AddAction("", "Save INI", [] {
            notify::Notice("Better Chases+", cfg::Save() ? "Settings & warrants saved to ini" : "ERROR: ini not saved");
            });
        menu::AddAction("", "Load INI", [] {
            notify::Notice("Better Chases+", cfg::Load() ? "Settings & warrants loaded from ini" : "No ini file");
            });
        menu::AddAction("Arrest Warrants", "Issue Character Warrant", [] {
            warrants::IssuePlayerWarrant();
            });
        menu::AddAction("Arrest Warrants", "Clear All Warrants", [] {
            warrants::ClearAll();
            notify::Notice("Better Chases+", "All warrants cleared");
            });
    }

    void ScriptMain()
    {
        cfg::Load();
        RegisterActions();

        while (true)
        {
            cache::NewFrame();
            menu::Update();
            wanted::Update();
            peds::Update();
            witnesses::Update();
            chase::Update();
            tactics::Update();
            warrants::Update();
            warrants::DrawMarkers();
            hud::Draw(menu::PreviewHud());
            witnesses::DrawDebug();
            notify::Draw();
            scriptWait(0);
        }
    }
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID)
{
    switch (reason)
    {
    case DLL_PROCESS_ATTACH:
        cfg::Init(hModule);
        scriptRegister(hModule, ScriptMain);
        keyboardHandlerRegister(input::OnKeyboard);
        break;
    case DLL_PROCESS_DETACH:
        keyboardHandlerUnregister(input::OnKeyboard);
        scriptUnregister(hModule);
        break;
    }
    return TRUE;
}
