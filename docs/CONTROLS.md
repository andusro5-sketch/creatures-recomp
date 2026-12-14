# Controls

| | Controller | Keyboard |
|---|---|---|
| Move | D-pad, left stick | A / D, Left / Right |
| Jump (joystick up) | A / Cross, and up on the D-pad or stick | W, Up |
| Shoot (fire) | X / Square, B / Circle | Space, Ctrl |
| Start, confirm on the game's screens | A / Cross | Enter, Space |
| The game's own pause (RUN/STOP) | Back / Select | P |
| The port's pause menu | Start | Esc |
| Fullscreen | | F11, Alt+Enter |
| Widescreen on / off | | F9 |
| SID 6581 / 8580 | | F10 |
| Music in the levels on / off (on a "get ready" screen) | Right / left | Right / left |
| Skip the "LOADING" screen (island map) | Fire | Fire |
| Problem report (saves the machine state) | | F12 |

Music: the original starts every stage with its music off (the note icon on the "get ready" screen says OFF), and
right / left there switch it on / off for that stage. The port starts each stage the way you last chose instead, with
music on until you choose otherwise; "MUSIC" in the pause menu and `music` under `[sound]` in `creatures.ini` set it
too.

Up on the stick or D-pad jumps as on the original joystick. Set `up_jumps = 0` in `creatures.ini` (or "UP ON STICK
JUMPS" in the pause menu) to jump only with the jump button.

All bindings are in `creatures.ini`: `[keyboard]` takes SDL key names, `[controller]` takes SDL button names
(`a b x y back start leftshoulder rightshoulder dpup dpdown dpleft dpright lt rt`, and also `Cross Circle Square
Triangle LB RB LT RT`). Several per action, separated by commas.
