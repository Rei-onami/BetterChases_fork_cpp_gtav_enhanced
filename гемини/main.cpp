// main.cpp - точка входа и главный цикл.
// Новый модуль: свой .cpp/.h и один вызов Update() в цикле.
#include <windows.h>
#include "inc/main.h"
#include "data/cache.h"
#include "data/config.h"
#include "data/input.h"
#include "data/menu.h"
#include "data/notify.h"
#include "data/hud.h"
#include "data/wanted.h"

namespace
{
    void RegisterActions()
    {
        static bool done = false;    // скрипт может перезапускаться после загрузки
        if (done) return;
        done = true;

        menu::AddAction("", "Save INI", [] {
            notify::Notice("Better Chases+", cfg::Save() ? "Settings saved to ini" : "ERROR: ini not saved");
        });
        menu::AddAction("", "Load INI", [] {
            notify::Notice("Better Chases+", cfg::Load() ? "Settings loaded from ini" : "No ini file");
        });
        menu::AddAction("", "Test UI", [] {
            notify::Notice("LSPD: VEHICLE IDENTIFIED", "Model: Test~n~Plate: 00AAA000");
            notify::Hint("The chase has gone on too long and is escalating.");
            notify::Big("WARRANT LIFTED", ui::BLUE);
        });
    }

    void ScriptMain()
    {
        cfg::Load();                 // автозагрузка только при старте
        RegisterActions();

        while (true)
        {
            cache::NewFrame();
            menu::Update();
            wanted::Update();
            hud::Draw(menu::PreviewHud());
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
