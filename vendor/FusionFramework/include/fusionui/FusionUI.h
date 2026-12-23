#pragma once
#include "fusionui/Abi.h"

#include <cstddef>
#include <cstdint>

namespace F4SE { class MessagingInterface; }

// The consumer's version, set by fusionui_use() from the target's `fusionui.version` value or set_version().
#ifndef FUSIONUI_MOD_VERSION
#define FUSIONUI_MOD_VERSION ""
#endif

namespace fusionui {
    enum class Device : std::uint8_t { KeyboardMouse = FUSIONUI_DEVICE_KEYBOARD_MOUSE, Gamepad = FUSIONUI_DEVICE_GAMEPAD };

    struct FrameContext {
        float width{};
        float height{};
        float deltaSeconds{};
        float cursorX{};
        float cursorY{};
        Device device{};
        bool focused{};
        ID3D11Device* d3d{};
        ID3D11DeviceContext* context{};
        float leftStickX{}, leftStickY{}, rightStickX{}, rightStickY{};   // raw, +y = up
    };

    struct ClientOptions {
        const char* name = "";
        bool modal = true;
        bool pausesGame = false;
        // Right stick shows and moves a pointer that A clicks. Views that drive their own pointer
        // (the map) turn this off.
        bool padPointer = true;
        // Kit sizes follow common::UiScale (see fusionui/Common.h). Views laid out in physical pixels turn this off
        // and scale with the text scale alone.
        bool scaleWithResolution = true;
        // Draw this client's content inside MOD SETTINGS, with a shared mod selector on the left.
        bool settings = false;
        // Label and category: plain text, or a "$Key" of your translations.
        const char* settingsLabel = "";
        const char* settingsIcon = "";
        const char* settingsCategory = "Script Extender";
        // Shown in the MOD SETTINGS header so players can report which build they run.
        const char* settingsVersion = FUSIONUI_MOD_VERSION;
        // While focused, typed characters stop here instead of also reaching game menus. Opt in when
        // a vanilla menu stays open underneath the client (the console), or its text field fills too.
        bool capturesCharacters = false;
        // Overlays hide while a save or cell loads and while the screen fades (they draw above LoadingMenu and
        // FaderMenu); only a client that draws the load screen itself opts out.
        bool drawsDuringLoad = false;
        // Puts every setting on this page back to its default; the page header then shows "Reset all" with a confirm popup.
        // Render thread.
        void (*settingsReset)() = nullptr;
        // A modal that reads no game state may open over the title menu too (a message box the engine shows there);
        // others are refused until a game is loaded. An overlay with it draws over the title menu (the menu's own
        // art); others hide there. Older DLLs ignore it and refuse.
        bool opensAtTitle = false;
        // While the pause menu is open (Esc, or FO4 pausing on its own when the window loses focus) every client hides,
        // and a modal gives up input and cursor but stays open and comes back when the menu closes. Opt in only for what
        // belongs over the pause menu: its own rows, or a box mirroring a vanilla menu shown over it. Settings pages
        // and a load screen during a load show without it.
        // The tail padding 1.2 headers ended with. Their size argument covers it, so it is never read as an option.
        std::uint8_t reservedPadding[7]{};
        bool showsOverPauseMenu = false;
        // New fields go here, at the end: Register reads only as much of this struct as the caller's headers had.
    };

    class Client {
    public:
        virtual ~Client() = default;
        // Called every frame the client is open, with this client's ImGui context current.
        virtual void Draw(const FrameContext& frame) = 0;
        // Called before settings chrome and Draw; true keeps the client's own family selector.
        virtual bool PrepareAppearance() { return false; }
        // Optional page links below the shared settings mod selector; render thread, same context.
        virtual void DrawSettingsNavigation(const FrameContext&) {}
        // Called once after the context, fonts and style exist; load textures here.
        virtual void OnContextCreated(const FrameContext&) {}
        virtual void OnFocusChanged(bool) {}
        // D3D objects the client created are invalid; drop them (they are reloaded lazily).
        virtual void OnDeviceLost() {}
    };

    // Must be called before the game reaches kPostLoad completion or any time after; calls made
    // before kPostLoad are queued. `client` must outlive the plugin. Leave `optionsSize` at its default: it tells the
    // DLL how long the caller's ClientOptions is, so a plugin built against older headers keeps working on a newer DLL.
    bool Register(Client& client, const ClientOptions& options, std::size_t optionsSize = sizeof(ClientOptions));
    // Main-thread safe from any thread (marshaled). Returns false if another modal holds focus
    // or no host is available.
    bool Open(Client& client);
    // As Open, but over the focused modal instead of being refused: that one stays drawn underneath, without input,
    // and gets focus back when this client closes. Use it for a window a modal opens from itself (the map's Challenges).
    bool OpenOver(Client& client);
    void Close(Client& client);
    void SetPausesGame(Client& client, bool pausesGame);
    bool IsOpen(const Client& client);
    bool Available();
    // The device in use: the one the last input came from. Focus, cursor and navigation go by it.
    Device ActiveDevice();
    // Whose buttons to show while `inUse` is in use, by the player's Button prompts setting; in Draw, common::ActiveDevice().
    Device PromptDevice(Device inUse);
    // Moves the shared game cursor (render-target pixels).
    void SetCursor(float x, float y);
    // Call from Draw while a text field is active: the controller's on-screen keyboard then sends B to it as Escape
    // (cancel) instead of Enter. Applies to the client's next frame; render thread.
    void PadKeyboardBackCancels();
    // A Pip-Boy screen look (scanlines, glow, a rolling bar, a gentle flicker) over what HUD clients draw: FusionHUD.toml
    // [General] bCrtEffect. It never moves a pixel, so crosshairs and markers stay on target. Any thread.
    void SetHudCrt(bool on);
    // Call from Draw on each frame the client draws HUD pieces, so they get the look above while it is on. Render thread.
    void DrawsHud();

    // F4SE plugin message (no data) asking the receiving mod to open its main FusionUI window, as its
    // hotkey would. Sent on the game thread, e.g. by the Dev Tools launcher.
    inline constexpr std::uint32_t kOpenWindowMessage = 0x4232574FU;  // 'B2WO'
}
