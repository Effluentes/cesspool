# 03. `DisplayAO` State Machine & HMI

> Synced: `2026-12-23`.

Files: `runtime/actors/display_ao/include/runtime/actors/display_ao/DisplayAO.hh`, `runtime/actors/display_ao/src/DisplayAO.cc`, `platforms/esp32/human_machine_interface/display/src/Display.cc`.

- **Subscriptions:** `CONFIG_LOADED_SIG`, `DISPLAY_SHOW_FIRST_CONFIGURATION_SIG`, `DISPLAY_SHOW_ERROR_SIG`, `DISPLAY_PROVISIONING_STATUS_SIG`, `DISPLAY_DEVICE_CLAIM_SIG`, `DISPLAY_DEVICE_CLAIMED_SIG`.
- **Input:** `InputDevice` calls `onInput()` on its own task, which posts `DISPLAY_INPUT_SIG` (ADR-016).
- **Texts and menus:** `packages/human_machine_interface/presentation/`.
- **Timers (`toQpTicks`, `1 tick = 1 ms`):**
  - `transitionTimer_` — `3s` in `postSplash` (`TRANSITION_TIMEOUT_SIG`)
  - `screensaverTimer_` — `1min` inactivity in `interactive` (`SCREENSAVER_TIMEOUT_SIG`)

## State Transition Diagram

```mermaid
stateDiagram-v2
    [*] --> splash

    splash --> postSplash : CONFIG_LOADED_SIG
    splash --> firstConfiguration : DISPLAY_SHOW_FIRST_CONFIGURATION_SIG
    splash --> error : DISPLAY_SHOW_ERROR_SIG

    postSplash --> operational : TRANSITION_TIMEOUT_SIG (3s)
    postSplash --> firstConfiguration : DISPLAY_SHOW_FIRST_CONFIGURATION_SIG
    postSplash --> error : DISPLAY_SHOW_ERROR_SIG

    firstConfiguration --> postSplash : CONFIG_LOADED_SIG
    firstConfiguration --> error : DISPLAY_SHOW_ERROR_SIG

    error --> postSplash : CONFIG_LOADED_SIG
    error --> firstConfiguration : DISPLAY_SHOW_FIRST_CONFIGURATION_SIG

    state operational {
        [*] --> interactive

        state interactive {
            [*] --> home : homeScreen != mainMenu
            [*] --> menu : homeScreen == mainMenu

            menu --> sensors : SELECT [0: Sensors]
            menu --> settings : SELECT [1: Settings]
            menu --> home : HOME [homeScreen != mainMenu]

            sensors --> menu : BACK / HOME(mainMenu)
            sensors --> home : HOME [homeScreen != mainMenu]

            settings --> homeScreenSettings : SELECT [0: Home screen]
            settings --> languageSettings : SELECT [1: Language]
            settings --> screensaverSettings : SELECT [2: Screensaver]
            settings --> settings : SELECT [3: Reset] / publish SYSTEM_RESET_REQ_SIG
            settings --> menu : BACK / HOME(mainMenu)
            settings --> home : HOME [homeScreen != mainMenu]

            homeScreenSettings --> settings : SELECT / publish CONFIG_CHANGED_SIG or BACK
            languageSettings --> settings : SELECT / publish CONFIG_CHANGED_SIG or BACK
            screensaverSettings --> settings : SELECT / publish CONFIG_CHANGED_SIG or BACK

            home --> menu : BACK or CONFIG_LOADED_SIG [homeScreen == mainMenu]
        }

        interactive --> screensaver : SCREENSAVER_TIMEOUT_SIG (1min)
        screensaver --> interactive : any input or CONFIG_LOADED_SIG [disabled] (restores screensaverReturnView_)
    }

    operational --> deviceClaim : DISPLAY_DEVICE_CLAIM_SIG [code not dismissed]
    deviceClaim --> operational : DISPLAY_DEVICE_CLAIMED_SIG or BACK / HOME / SELECT
    operational --> error : DISPLAY_SHOW_ERROR_SIG
    operational --> firstConfiguration : DISPLAY_SHOW_FIRST_CONFIGURATION_SIG
```

## `SETTINGS` Menu Items

| Index | English | Polish (UI language) | Status |
|---|---|---|---|
| `0` | Home screen | Ekran glowny | Active (`SELECT` persists NVS, `BACK` → `settings`) |
| `1` | Language | Jezyk | Active (`English` / `Polski`) |
| `2` | Screensaver | Wygaszacz | Active (`Disabled` / `Sensors` / `Tank level`) |
| `3` | Reset | Resetuj | Active (`bus::publish<SYSTEM_RESET_REQ_SIG>` → `SystemAO::rebooting`) |
| `4` | Factory reset | Reset fabryczny | Active (`bus::publish<FACTORY_RESET_REQ_SIG>` → erase NVS → `rebooting`) |
| `5` | Update | Aktualizacja | Pending OTA (`P2-1`) |
