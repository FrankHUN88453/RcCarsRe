-- Settings page test: an example mod for the RcCarsRe Lua scripting (docs/modding/LUA_SCRIPTING.en.md).
-- It does nothing in a race: it only declares 25 options (sliders, switches and choices by turns), so its page on
-- the Mods screen (Settings) is longer than the screen and shows the scroll bar, the mouse wheel, PgUp / PgDn and
-- the arrow keys. Every change is written to the log (game_dbg.log) by onOptionChanged, and the values are read
-- back with rc.setting when the scripts load. The values are stored in Saves\Mods\zz_optstest.ini.
-- The "zz_" prefix puts it at the end of the mod list.

local opts = {}
for i = 1, 25 do
  local k = i % 3
  if k == 1 then          -- a slider: min .. max in steps
    opts[#opts + 1] = {key = "s" .. i, type = "slider", min = 0, max = 10, step = 1, default = i % 11,
                       label = "Option " .. i .. " slider"}
  elseif k == 2 then      -- a switch (true / false)
    opts[#opts + 1] = {key = "b" .. i, type = "bool", default = i % 2 == 0, label = "Option " .. i .. " switch"}
  else                    -- a choice: the stored values and the labels shown for them
    opts[#opts + 1] = {key = "e" .. i, type = "enum", values = {"a", "b", "c"}, default = "b",
                       label = "Option " .. i .. " choice", labels = {"First", "Second", "Third"}}
  end
end
rc.options(opts)

function onLoad()
  rc.log("zz_optstest loaded, API " .. rc.version .. ": s1 = " .. tostring(rc.setting("s1")) ..
         ", b2 = " .. tostring(rc.setting("b2")) .. ", e3 = " .. tostring(rc.setting("e3")))
end

function onOptionChanged(key, value)
  rc.log("zz_optstest: " .. key .. " = " .. tostring(value))
end
