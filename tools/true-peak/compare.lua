-- Run in REAPER with an empty default template. Creates one scratch tab.
local r = reaper
local dir = debug.getinfo(1, "S").source:match("@(.+[/\\])")
assert(r.file_exists(dir .. "input.wav"), "Generate input.wav next to this script")
for _, stem in ipairs({"installed", "pro-l"}) do
    assert(not r.file_exists(dir .. stem .. ".wav"), "Use an empty run folder")
end
local previous = r.EnumProjects(-1)
r.Main_OnCommand(40859, 0)
assert(r.EnumProjects(-1) ~= previous and r.CountTracks(0) == 0, "Need a new empty tab")
local function set(name, value)
    r.GetSetProjectInfo(0, name, value, true)
end
local function str(name, value)
    r.GetSetProjectInfo_String(0, name, value, true)
end
set("PROJECT_SRATE", 48000)
set("PROJECT_SRATE_USE", 1)
assert(r.InsertMedia(dir .. "input.wav", 0) > 0)
local t = r.GetTrack(0, 0)
assert(r.TrackFX_GetCount(t) == 0)
set("RENDER_BOUNDSFLAG", 1)
set("RENDER_SETTINGS", 0)
set("RENDER_TAILFLAG", 0)
set("RENDER_SRATE", 48000)
set("RENDER_CHANNELS", 2)
set("RENDER_NORMALIZE", 0)
set("RENDER_DITHER", 0)
str("RENDER_FORMAT", "ZXZhdyAAAA==")
str("RENDER_FILE", dir)

local function render(name, stem, parameters)
    local fx = r.TrackFX_AddByName(t, "VST3: " .. name, false, -1)
    assert(fx == 0, "Missing " .. name)
    for i, pair in pairs(parameters) do
        local _, label = r.TrackFX_GetParamName(t, fx, i, "")
        assert(label == pair[1], "Control mismatch at " .. i)
        assert(r.TrackFX_SetParamNormalized(t, fx, i, pair[2]))
    end
    local log = assert(io.open(dir .. stem .. ".tsv", "w"))
    for i = 0, r.TrackFX_GetNumParams(t, fx) - 1 do
        local _, label = r.TrackFX_GetParamName(t, fx, i, "")
        local _, display = r.TrackFX_GetFormattedParamValue(t, fx, i, "")
        log:write(i, "\t", label, "\t", r.TrackFX_GetParamNormalized(t, fx, i), "\t", display, "\n")
    end
    log:close()
    str("RENDER_PATTERN", stem)
    r.Main_OnCommand(42230, 0)
    assert(r.file_exists(dir .. stem .. ".wav"), "Missing render for " .. name)
    r.TrackFX_Delete(t, fx)
end

render("limiter1 (Patrick Bourget)", "installed", {
    [0]={"Gain", .5}, [1]={"Ceiling", 11/12}, [9]={"True Peak", 1},
    [10]={"Oversampling", 2/3}, [11]={"Lookahead", .2}, [15]={"Dither", 0}, [17]={"DC Filter", 1}
})
render("Pro-L 2 (FabFilter)", "pro-l", {
    [0]={"Gain", 13/30}, [2]={"Lookahead", .2}, [9]={"Oversampling", 0},
    [10]={"True Peak Limiting", 1}, [11]={"Dithering", 0}, [18]={"Output Level", 29/30}
})
