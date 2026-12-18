#include "../data/menu.h"
#include "../data/input.h"
#include "../data/ui.h"
#include "../data/cache.h"
#include "../data/config.h"
#include <windows.h>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
    struct Item
    {
        std::string label;
        const cfg::Option* option = nullptr;
        std::string submenu;                 // полный путь страницы
        std::function<void()> action;
    };

    struct Action { std::string page, label; std::function<void()> fn; };
    struct Level  { std::string page; int selected; };

    std::vector<Action> s_actions;
    std::vector<Level> s_stack;             // пусто = меню закрыто
    std::vector<Item> s_items;              // пункты текущей страницы
    const cfg::Option* s_capture = nullptr; // ждём клавишу для этой настройки
    bool s_padWaitRelease = false;         // после открытия ждём, пока отпустят кнопки
    int s_hold = 0;                         // сколько раз подряд повторилось влево/вправо

    enum class Nav { None, Up, Down, Left, Right, Accept, Back };

    void BuildPage(const std::string& page)
    {
        s_items.clear();
        const std::string prefix = page.empty() ? "" : page + "/";

        auto addSub = [&](const std::string& path) {
            if (path.size() <= prefix.size() || path.compare(0, prefix.size(), prefix) != 0) return;
            const std::string name = path.substr(prefix.size(), path.find('/', prefix.size()) - prefix.size());
            const std::string full = prefix + name;
            for (const Item& i : s_items) if (i.submenu == full) return;
            Item item;
            item.label = name;
            item.submenu = full;
            s_items.push_back(item);
        };

        for (const cfg::Option& o : cfg::Options())
        {
            if (o.page == page)
            {
                Item item;
                item.label = o.label;
                item.option = &o;
                s_items.push_back(item);
            }
            else addSub(o.page);
        }
        for (const Action& a : s_actions)
        {
            if (a.page != page) { addSub(a.page); continue; }
            Item item;
            item.label = a.label;
            item.action = a.fn;
            s_items.push_back(item);
        }
    }

    void Open()  { s_stack = { { "", 0 } }; BuildPage(""); s_padWaitRelease = true; }
    void Close() { s_stack.clear(); s_items.clear(); s_capture = nullptr; }

    std::string KeyName(int vk)
    {
        if (vk == 0) return "none";
        UINT scan = MapVirtualKeyA(vk, MAPVK_VK_TO_VSC);
        if (vk >= VK_PRIOR && vk <= VK_DELETE) scan |= 0x100;   // навигационный блок
        char name[32] = {};
        if (GetKeyNameTextA(static_cast<LONG>(scan << 16), name, sizeof(name)) > 0) return name;
        snprintf(name, sizeof(name), "0x%02X", vk);
        return name;
    }

    std::string PadName(int c)
    {
        switch (c)
        {
        case 0:   return "none";
        case 188: return "D-Up";
        case 187: return "D-Down";
        case 189: return "D-Left";
        case 190: return "D-Right";
        case 201: return "A";
        case 202: return "B";
        case 203: return "X";
        case 204: return "Y";
        case 205: return "LB";
        case 206: return "RB";
        case 207: return "LT";
        case 208: return "RT";
        case 209: return "LS";
        case 210: return "RS";
        default:  return std::to_string(c);
        }
    }

    std::string ValueText(const cfg::Option& o)
    {
        if (o.type == cfg::Type::Bool) return *static_cast<bool*>(o.ptr) ? "ON" : "off";
        const int v = *static_cast<int*>(o.ptr);
        switch (o.type)
        {
        case cfg::Type::Key:        return s_capture == &o ? "press key..." : KeyName(v);
        case cfg::Type::PadButton:  return "< " + PadName(v) + " >";
        case cfg::Type::WantedMode: return v == cfg::WANTED_FULL ? "< Full >" : "< Passive >";
        default:                    return "< " + std::to_string(v) + " >";
        }
    }

    void Change(const cfg::Option& o, int dir, int mult)
    {
        if (o.type == cfg::Type::Bool) { bool* b = static_cast<bool*>(o.ptr); *b = !*b; return; }
        if (o.type == cfg::Type::Key) return;
        int* p = static_cast<int*>(o.ptr);
        int v = *p + dir * o.step * mult;
        // упёрлись в край и жмём дальше - переходим на другой край
        if (v > o.max) v = *p == o.max ? o.min : o.max;
        if (v < o.min) v = *p == o.min ? o.max : o.min;
        *p = v;
    }

    void Handle(Nav nav, bool repeat)
    {
        if (nav == Nav::None || s_stack.empty()) return;
        Level& level = s_stack.back();
        const int count = static_cast<int>(s_items.size());
        if (count == 0) return;

        if (s_capture)   // пока ждём клавишу, с пада работает только отмена
        {
            if (nav == Nav::Back) s_capture = nullptr;
            return;
        }
        s_hold = repeat ? s_hold + 1 : 0;
        const int mult = s_hold > 30 ? 10 : s_hold > 12 ? 3 : 1;   // ускорение при удержании
        const Item& item = s_items[level.selected];

        switch (nav)
        {
        case Nav::Up:    level.selected = (level.selected + count - 1) % count; break;
        case Nav::Down:  level.selected = (level.selected + 1) % count; break;
        case Nav::Left:  if (item.option) Change(*item.option, -1, mult); break;
        case Nav::Right: if (item.option) Change(*item.option, +1, mult); break;
        case Nav::Back:
            s_stack.pop_back();
            if (!s_stack.empty()) BuildPage(s_stack.back().page);
            break;
        case Nav::Accept:
            if (repeat) break;
            if (!item.submenu.empty())
            {
                const std::string path = item.submenu;   // копия: BuildPage очистит item
                s_stack.push_back({ path, 0 });
                BuildPage(path);
            }
            else if (item.action) item.action();
            else if (item.option)
            {
                if (item.option->type == cfg::Type::Key) s_capture = item.option;
                else Change(*item.option, +1, 1);
            }
            break;
        default: break;
        }
    }

    Nav KeyToNav(int vk)
    {
        switch (vk)
        {
        case VK_UP:     case VK_NUMPAD8: return Nav::Up;
        case VK_DOWN:   case VK_NUMPAD2: return Nav::Down;
        case VK_LEFT:   case VK_NUMPAD4: return Nav::Left;
        case VK_RIGHT:  case VK_NUMPAD6: return Nav::Right;
        case VK_RETURN: case VK_NUMPAD5: return Nav::Accept;
        case VK_BACK:   case VK_NUMPAD0: return Nav::Back;
        default:                         return Nav::None;
        }
    }

    void Keyboard()
    {
        input::KeyEvent e;
        while (input::Pop(e))
        {
            if (s_capture)
            {
                if (e.repeat) continue;
                int* p = static_cast<int*>(s_capture->ptr);
                if (e.vk == VK_DELETE) *p = 0;               // Delete - убрать клавишу
                else if (e.vk != VK_ESCAPE) *p = e.vk;       // Esc - отмена
                s_capture = nullptr;
                continue;
            }
            const int k1 = cfg::o.menuKey1, k2 = cfg::o.menuKey2;
            // если MenuKey2 стёрта, меню всё равно открывается по F7
            if (e.vk == (k2 ? k2 : VK_F7) && !e.repeat && (k1 == 0 || input::Held(k1)))
            {
                if (s_stack.empty()) Open(); else Close();
                continue;
            }
            Handle(KeyToNav(e.vk), e.repeat);
        }
    }

    // навигация с геймпада, только пока меню открыто
    void Gamepad()
    {
        static Nav last = Nav::None;
        static int repeatAt = 0;

        Nav nav = Nav::None;
        if      (PAD::IS_DISABLED_CONTROL_PRESSED(2, 188)) nav = Nav::Up;
        else if (PAD::IS_DISABLED_CONTROL_PRESSED(2, 187)) nav = Nav::Down;
        else if (PAD::IS_DISABLED_CONTROL_PRESSED(2, 189)) nav = Nav::Left;
        else if (PAD::IS_DISABLED_CONTROL_PRESSED(2, 190)) nav = Nav::Right;
        else if (PAD::IS_DISABLED_CONTROL_PRESSED(2, 201)) nav = Nav::Accept;
        else if (PAD::IS_DISABLED_CONTROL_PRESSED(2, 202)) nav = Nav::Back;
        if (nav != Nav::None && input::UsingKeyboard()) nav = Nav::None;

        if (s_padWaitRelease)
        {
            if (nav == Nav::None) s_padWaitRelease = false;
            last = Nav::None;
            return;
        }

        const int now = cache::Now();
        if (nav != last)
        {
            last = nav;
            repeatAt = now + 350;
            // не срабатываем от кнопок комбинации, пока зажата первая
            const bool combo = cfg::o.padButton1 && PAD::IS_DISABLED_CONTROL_PRESSED(2, cfg::o.padButton1);
            if (!combo) Handle(nav, false);
        }
        else if (nav != Nav::None && now >= repeatAt)
        {
            repeatAt = now + 90;
            Handle(nav, true);
        }
    }

    void Draw()
    {
        constexpr int VISIBLE = 12;
        const Level& level = s_stack.back();
        const int count = static_cast<int>(s_items.size());
        int first = level.selected - VISIBLE / 2;
        if (first > count - VISIBLE) first = count - VISIBLE;
        if (first < 0) first = 0;

        const float x = 40, w = 340, row = 27;
        float y = 120;
        ui::Rect(x, y, w, 36, ui::BLUE);
        const size_t slash = level.page.find_last_of('/');
        const std::string title = level.page.empty() ? "Better Chases+"
                                  : level.page.substr(slash == std::string::npos ? 0 : slash + 1);
        ui::Text(title.c_str(), x + w / 2, y + 5, 0.45f, ui::WHITE, 0, true);
        y += 36;

        for (int i = first; i < count && i < first + VISIBLE; ++i, y += row)
        {
            const Item& item = s_items[i];
            const bool sel = i == level.selected;
            const ui::Color fg = sel ? ui::Color{ 0, 0, 0, 255 } : ui::WHITE;
            ui::Rect(x, y, w, row, sel ? ui::Color{ 235, 235, 235, 240 } : ui::BLACK);
            ui::Text(item.label.c_str(), x + 8, y + 3, 0.32f, fg);
            const std::string value = item.option ? ValueText(*item.option)
                                      : !item.submenu.empty() ? ">>" : "";
            if (!value.empty()) ui::Text(value.c_str(), x + w - 55, y + 3, 0.32f, fg, 0, true);
        }

        char footer[32];
        snprintf(footer, sizeof(footer), "%d / %d", level.selected + 1, count);
        ui::Rect(x, y, w, 24, ui::BLACK);
        ui::Text(footer, x + w / 2, y + 2, 0.28f, ui::GOLD, 0, true);
    }
}

namespace menu
{
    void AddAction(const char* page, const char* label, std::function<void()> fn)
    {
        s_actions.push_back({ page, label, std::move(fn) });
    }

    bool PreviewHud()
    {
        if (s_stack.empty()) return false;
        const std::string& p = s_stack.back().page;
        return p.size() >= 4 && p.compare(p.size() - 4, 4, "/HUD") == 0;
    }

    void Update()
    {
        Keyboard();      // события приходят сами, нативы не вызываются

        if (input::PadComboPressed())
        {
            if (s_stack.empty()) Open(); else Close();
        }
        if (s_stack.empty()) return;

        // чтобы стрелки/крестовина не открывали телефон, радио, выбор героя и т.п.
        static const int blocked[] = { 19, 20, 21, 27, 47, 74, 80, 85, 140, 172, 173, 174, 175, 176, 177 };
        for (int c : blocked) PAD::DISABLE_CONTROL_ACTION(0, c, TRUE);

        Gamepad();
        if (!s_stack.empty()) Draw();
    }
}
