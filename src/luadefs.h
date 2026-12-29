// What the game's Lua offers, in the notation of ---@param and ---@return. The names were read out of a running game (v1.15.33), so they are all there and nothing else is.
#pragma once
namespace ls {
static const char kStd[] =
R"LUA(---Goes through a table in the order 1, 2, 3, ... up to the first gap.
---@param t table
---@return function, table, integer
function ipairs(t) end
---Goes through every key and value of a table, in no particular order.
---@param t table
---@return function, table, nil
function pairs(t) end
---The key and value after this key. next(t) == nil tells you that a table is empty.
---@param t table
---@param key any?
---@return any key
---@return any value
function next(t, key) end
---The number in a text, or nil if there is none.
---@param value any
---@param base integer? 2 to 36, for texts such as "ff"
---@return number? number
function tonumber(value, base) end
---Any value as text.
---@param value any
---@return string text
function tostring(value) end
---What kind of value it is: "nil", "number", "string", "boolean", "table" or "function".
---@param value any
---@return string kind
function type(value) end
math = {}
---3.14159...
---@type number
math.pi = 0
---Larger than any other number.
---@type number
math.huge = 0
---The largest whole number.
---@type integer
math.maxinteger = 0
---The smallest whole number.
---@type integer
math.mininteger = 0
---Without its sign.
---@param x number
---@return number
function math.abs(x) end
---Angle whose cosine is x, in radians.
---@param x number -1 to 1
---@return number radians
function math.acos(x) end
---Angle whose sine is x, in radians.
---@param x number -1 to 1
---@return number radians
function math.asin(x) end
---Angle whose tangent is y / x, in radians. With both given it knows all four quarters.
---@param y number
---@param x number? 1 if left out
---@return number radians
function math.atan(y, x) end
---Rounds up.
---@param x number
---@return integer
function math.ceil(x) end
---@param radians number
---@return number
function math.cos(radians) end
---Radians to degrees.
---@param radians number
---@return number degrees
function math.deg(radians) end
---e to the power of x.
---@param x number
---@return number
function math.exp(x) end
---Rounds down.
---@param x number
---@return integer
function math.floor(x) end
---What is left after dividing x by y. It has the sign of x, x % y has the sign of y.
---@param x number
---@param y number
---@return number
function math.fmod(x, y) end
---Logarithm, natural if no base is given.
---@param x number
---@param base number?
---@return number
function math.log(x, base) end
---The largest of the numbers.
---@param x number
---@param ... number
---@return number
function math.max(x, ...) end
---The smallest of the numbers.
---@param x number
---@param ... number
---@return number
function math.min(x, ...) end
---The whole part and the rest.
---@param x number
---@return number whole
---@return number rest
function math.modf(x) end
---Degrees to radians.
---@param degrees number
---@return number radians
function math.rad(degrees) end
---Without arguments a number from 0 up to 1. With one: a whole number from 1 to m. With two: from m to n.
---@param m integer?
---@param n integer?
---@return number
function math.random(m, n) end
---Starts the random numbers at a chosen point. The same seed gives the same numbers.
---@param seed number
function math.randomseed(seed) end
---@param radians number
---@return number
function math.sin(radians) end
---Square root.
---@param x number
---@return number
function math.sqrt(x) end
---@param radians number
---@return number
function math.tan(radians) end
---As a whole number, or nil if it has decimals.
---@param x number
---@return integer?
function math.tointeger(x) end
---"integer", "float", or nil if it is no number.
---@param x any
---@return string?
function math.type(x) end
---Compares two whole numbers without their sign bit.
---@param m integer
---@param n integer
---@return boolean
function math.ult(m, n) end
table = {}
---Joins the entries to one text.
---@param list table
---@param separator string?
---@param from integer?
---@param to integer?
---@return string
function table.concat(list, separator, from, to) end
---Adds a value at the end, or at a place in between: table.insert(list, place, value).
---@param list table
---@param value any
function table.insert(list, value) end
---Copies entries from one place to another, also into another table.
---@param from table
---@param first integer
---@param last integer
---@param at integer
---@param to table?
---@return table
function table.move(from, first, last, at, to) end
---A table of all arguments, with their number in n.
---@param ... any
---@return table
function table.pack(...) end
---Takes an entry out and gives it back. The last one if no place is given.
---@param list table
---@param place integer?
---@return any value
function table.remove(list, place) end
---Sorts the entries in place. less(a, b) says if a comes before b.
---@param list table
---@param less function?
function table.sort(list, less) end
---The entries as separate values.
---@param list table
---@param from integer?
---@param to integer?
---@return any
function table.unpack(list, from, to) end
string = {}
---Codes of the letters.
---@param s string
---@param from integer?
---@param to integer?
---@return integer
function string.byte(s, from, to) end
---Text out of letter codes.
---@param ... integer
---@return string
function string.char(...) end
---A function as bytes.
---@param f function
---@return string
function string.dump(f) end
---Looks for a pattern. Gives where it begins and ends, or nil.
---@param s string
---@param pattern string
---@param from integer?
---@param plain boolean? true: no pattern, just this text
---@return integer? from
---@return integer? to
function string.find(s, pattern, from, plain) end
---Puts values into a text. %d whole number, %.2f two decimals, %s text, %02d with zeros in front, %% a percent sign.
---@param format string
---@param ... any
---@return string
function string.format(format, ...) end
---Goes through all places that match, for use in "for".
---@param s string
---@param pattern string
---@return function
function string.gmatch(s, pattern) end
---Replaces what matches.
---@param s string
---@param pattern string
---@param with any text, table or function
---@param most integer?
---@return string text
---@return integer count
function string.gsub(s, pattern, with, most) end
---Number of bytes. #s is shorter.
---@param s string
---@return integer
function string.len(s) end
---@param s string
---@return string
function string.lower(s) end
---The part that matches, or the parts in round brackets. nil if nothing does.
---@param s string
---@param pattern string
---@param from integer?
---@return string?
function string.match(s, pattern, from) end
---Packs numbers into bytes.
---@param format string
---@param ... any
---@return string
function string.pack(format, ...) end
---How many bytes string.pack makes.
---@param format string
---@return integer
function string.packsize(format) end
---The text several times in a row.
---@param s string
---@param times integer
---@param separator string?
---@return string
function string.rep(s, times, separator) end
---@param s string
---@return string
function string.reverse(s) end
---A part of the text. Negative numbers count from the end.
---@param s string
---@param from integer
---@param to integer?
---@return string
function string.sub(s, from, to) end
---Numbers out of bytes that string.pack made.
---@param format string
---@param s string
---@param from integer?
---@return any
function string.unpack(format, s, from) end
---@param s string
---@return string
function string.upper(s) end
debug = {}
)LUA"
;
static const char kMc[] =
R"LUA(---Writes to the log. In the MC creator it shows on the Log tab, in the game nowhere.
---@param text any
function debug.log(text) end
input = {}
---Reads an on/off channel of the composite wired to the script. Only in onTick.
---@param index integer channel, 1 to 32
---@return boolean value
function input.getBool(index) end
---Reads a number channel of the composite wired to the script. Only in onTick.
---@param index integer channel, 1 to 32
---@return number value
function input.getNumber(index) end
output = {}
---Sets an on/off channel of the script's composite output. It keeps the value until you set it again. Only in onTick.
---@param index integer channel, 1 to 32
---@param value boolean
function output.setBool(index, value) end
---Sets a number channel of the script's composite output. It keeps the value until you set it again. Only in onTick.
---@param index integer channel, 1 to 32
---@param value number
function output.setNumber(index, value) end
property = {}
---Value of a property toggle on this microcontroller.
---@param label string its name
---@return boolean value
function property.getBool(label) end
---Value of a property number, slider or dropdown on this microcontroller.
---@param label string its name
---@return number value
function property.getNumber(label) end
---Value of a property text on this microcontroller.
---@param label string its name
---@return string value
function property.getText(label) end
screen = {}
---Width of the monitor in pixels. Only in onDraw.
---@return number width
function screen.getWidth() end
---Height of the monitor in pixels. Only in onDraw.
---@return number height
function screen.getHeight() end
---Color for everything drawn after this. Only in onDraw.
---@param r number red, 0 to 255
---@param g number green, 0 to 255
---@param b number blue, 0 to 255
---@param a number? 0 see-through to 255 solid. 255 if left out
function screen.setColor(r, g, b, a) end
---Fills the whole monitor with the color.
function screen.drawClear() end
---@param x1 number
---@param y1 number
---@param x2 number
---@param y2 number
function screen.drawLine(x1, y1, x2, y2) end
---Outline of a circle.
---@param x number middle
---@param y number middle
---@param radius number
function screen.drawCircle(x, y, radius) end
---Filled circle.
---@param x number middle
---@param y number middle
---@param radius number
function screen.drawCircleF(x, y, radius) end
---Outline of a rectangle. It covers one pixel more than width and height.
---@param x number left
---@param y number top
---@param width number
---@param height number
function screen.drawRect(x, y, width, height) end
---Filled rectangle.
---@param x number left
---@param y number top
---@param width number
---@param height number
function screen.drawRectF(x, y, width, height) end
---Outline of a triangle.
---@param x1 number
---@param y1 number
---@param x2 number
---@param y2 number
---@param x3 number
---@param y3 number
function screen.drawTriangle(x1, y1, x2, y2, x3, y3) end
---Filled triangle.
---@param x1 number
---@param y1 number
---@param x2 number
---@param y2 number
---@param x3 number
---@param y3 number
function screen.drawTriangleF(x1, y1, x2, y2, x3, y3) end
---Text in letters 4 pixels wide and 5 high, 5 pixels apart.
---@param x number left
---@param y number top
---@param text string
function screen.drawText(x, y, text) end
---Text inside a box. Long lines wrap at the spaces.
---@param x number left
---@param y number top
---@param w number width of the box
---@param h number height of the box
---@param text string
---@param h_align number? -1 left, 0 middle, 1 right
---@param v_align number? -1 top, 0 middle, 1 bottom
function screen.drawTextBox(x, y, w, h, text, h_align, v_align) end
---The map, with this place of the world in the middle.
---@param x number world x
---@param y number world z, called y on the map
---@param zoom number 0.1 to 50, kilometres across the screen
function screen.drawMap(x, y, zoom) end
---Color of deep water on the map, for the next drawMap.
---@param r number red, 0 to 255
---@param g number green, 0 to 255
---@param b number blue, 0 to 255
---@param a number? 0 to 255
function screen.setMapColorOcean(r, g, b, a) end
---Color of shallow water on the map, for the next drawMap.
---@param r number red, 0 to 255
---@param g number green, 0 to 255
---@param b number blue, 0 to 255
---@param a number? 0 to 255
function screen.setMapColorShallows(r, g, b, a) end
---Color of land on the map, for the next drawMap.
---@param r number red, 0 to 255
---@param g number green, 0 to 255
---@param b number blue, 0 to 255
---@param a number? 0 to 255
function screen.setMapColorLand(r, g, b, a) end
---Color of grass on the map, for the next drawMap.
---@param r number red, 0 to 255
---@param g number green, 0 to 255
---@param b number blue, 0 to 255
---@param a number? 0 to 255
function screen.setMapColorGrass(r, g, b, a) end
---Color of sand on the map, for the next drawMap.
---@param r number red, 0 to 255
---@param g number green, 0 to 255
---@param b number blue, 0 to 255
---@param a number? 0 to 255
function screen.setMapColorSand(r, g, b, a) end
---Color of snow on the map, for the next drawMap.
---@param r number red, 0 to 255
---@param g number green, 0 to 255
---@param b number blue, 0 to 255
---@param a number? 0 to 255
function screen.setMapColorSnow(r, g, b, a) end
---Color of rock on the map, for the next drawMap.
---@param r number red, 0 to 255
---@param g number green, 0 to 255
---@param b number blue, 0 to 255
---@param a number? 0 to 255
function screen.setMapColorRock(r, g, b, a) end
---Color of gravel on the map, for the next drawMap.
---@param r number red, 0 to 255
---@param g number green, 0 to 255
---@param b number blue, 0 to 255
---@param a number? 0 to 255
function screen.setMapColorGravel(r, g, b, a) end
map = {}
---Where a pixel of the drawn map is in the world.
---@param mapX number x given to drawMap
---@param mapY number y given to drawMap
---@param zoom number zoom given to drawMap
---@param screenW number width of the monitor
---@param screenH number height of the monitor
---@param pixelX number
---@param pixelY number
---@return number worldX
---@return number worldY
function map.screenToMap(mapX, mapY, zoom, screenW, screenH, pixelX, pixelY) end
---Where a place of the world is on the drawn map, in pixels.
---@param mapX number x given to drawMap
---@param mapY number y given to drawMap
---@param zoom number zoom given to drawMap
---@param screenW number width of the monitor
---@param screenH number height of the monitor
---@param worldX number
---@param worldY number
---@return number pixelX
---@return number pixelY
function map.mapToScreen(mapX, mapY, zoom, screenW, screenH, worldX, worldY) end
async = {}
---Sends an HTTP request to a program on this PC. One goes out at a time, and at most one answer comes back each tick, in httpReply.
---@param port integer
---@param request string begins with a slash, such as "/data?speed=3"
function async.httpGet(port, request) end
---@event
---Runs 60 times a second. The place for input, output and all calculations.
function onTick() end
---@event
---Runs whenever a monitor needs a picture, once for each monitor. The only place where screen works.
function onDraw() end
---@event
---An answer to async.httpGet.
---@param port integer
---@param request string what was sent
---@param reply string the answer, or an error such as "timeout"
function httpReply(port, request, reply) end
)LUA"
;
static const char kAddon[] =
R"LUA(---@class SWVoxelPos
---@field x integer
---@field y integer
---@field z integer
---@class SWPart
---@field name string
---@field pos SWVoxelPos
---@class SWTank: SWPart
---@field value number litres in it
---@field values table<integer, number> litres of each fluid
---@field capacity number
---@field fluid_type FLUID_TYPE
---@class SWSeat: SWPart
---@field seated_id integer object_id of who sits there
---@field seated_peer_id integer player who sits there
---@class SWButton: SWPart
---@field on boolean
---@class SWDial: SWPart
---@field value number
---@field value2 number
---@class SWHopper: SWPart
---@field values table<integer, number> amount of each RESOURCE_TYPE
---@field capacity number
---@class SWBattery: SWPart
---@field charge number 0 to 1
---@class SWWeapon: SWPart
---@field ammo number
---@field capacity number
---@class SWVehicleParts
---@field voxels integer
---@field mass number
---@field characters integer[]
---@field components SWVehiclePartLists
---@class SWVehiclePartLists
---@field signs SWPart[]
---@field seats SWSeat[]
---@field buttons SWButton[]
---@field dials SWDial[]
---@field tanks SWTank[]
---@field batteries SWBattery[]
---@field hoppers SWHopper[]
---@field guns SWWeapon[]
---@field rope_hooks SWPart[]
---@class SWAuthor
---@field name string
---@field steam_id integer
---@class SWVehicle
---@field tags_full string
---@field tags string[]
---@field group_id integer
---@field transform SWMatrix
---@field simulating boolean
---@field editable boolean
---@field invulnerable boolean
---@field static boolean
---@field name string
---@field authors SWAuthor[]
---@class SWObject
---@field object_type OBJECT_TYPE
---@field hp number
---@field incapacitated boolean
---@field dead boolean
---@field interactable boolean
---@field ai boolean
---@field name string
---@field creature_type CREATURE_TYPE
---@field scale number
---@class SWPlayer
---@field id integer peer_id
---@field name string
---@field admin boolean
---@field auth boolean
---@field steam_id integer
---@class SWZone
---@field tags_full string
---@field tags string[]
---@field name string
---@field transform SWMatrix
---@field size SWVoxelPos
---@field radius number
---@field type ZONE_TYPE
---@field parent_vehicle_id integer
---@field parent_relative_transform SWMatrix
---@class SWAddon
---@field name string
---@field path_id string
---@field file_store boolean
---@field location_count integer
---@class SWLocation
---@field name string
---@field tile string
---@field env_spawn_count integer
---@field env_mod boolean
---@field component_count integer
---@class SWComponent
---@field tags_full string
---@field tags string[]
---@field display_name string
---@field type string
---@field id integer
---@field dynamic_object_type OBJECT_TYPE
---@field transform SWMatrix
---@field vehicle_parent_component_id integer
---@field character_outfit_type OUTFIT_TYPE
---@field interactable boolean
---@field creature_type CREATURE_TYPE
---@field animal_type ANIMAL_TYPE
---@class SWSpawned
---@field tags_full string
---@field tags string[]
---@field display_name string
---@field type string
---@field transform SWMatrix
---@field id integer
---@field object_id integer
---@field group_id integer
---@field vehicle_ids integer[]
---@class SWTarget
---@field character integer
---@field vehicle integer
---@field x number
---@field y number
---@field z number
---@class SWClock
---@field hour integer
---@field minute integer
---@field daylight_factor number 1 at noon
---@field percent number 0 to 1 through the day
---@class SWWeather
---@field fog number
---@field rain number
---@field snow number
---@field wind number
---@field temp number
---@class SWTile
---@field name string
---@field sea_floor number
---@field cost number
---@field purchased boolean
---@field x integer only from getStartTile
---@field y integer only from getStartTile
---@field z integer only from getStartTile
---@class SWFish
---@field name string
---@field price number
---@field resource_type RESOURCE_TYPE
---@field equipment_type EQUIPMENT_TYPE
---@field is_net_catchable boolean
---@class SWHotspot: SWPlace
---@field r number radius
---@field resource_type RESOURCE_TYPE
---@class SWPlace
---@field x number
---@field y number
---@field z number
---@class SWOil: SWPlace
---@field r number radius
---@field oil number
---@class SWVolcano: SWPlace
---@field tile_x integer
---@field tile_y integer
---@class SWMatrix
---@class SWSettings
---@field third_person boolean
---@field third_person_vehicle boolean
---@field vehicle_damage boolean
---@field player_damage boolean
---@field npc_damage boolean
---@field sharks boolean
---@field fast_travel boolean
---@field teleport_vehicle boolean
---@field rogue_mode boolean
---@field auto_refuel boolean
---@field megalodon boolean
---@field map_show_players boolean
---@field map_show_vehicles boolean
---@field show_3d_waypoints boolean
---@field show_name_plates boolean
---@field day_length number
---@field infinite_money boolean
---@field settings_menu boolean
---@field unlock_all_islands boolean
---@field infinite_batteries boolean
---@field infinite_fuel boolean
---@field engine_overheating boolean
---@field no_clip boolean
---@field map_teleport boolean
---@field cleanup_vehicle boolean
---@field clear_fow boolean
---@field vehicle_spawning boolean
---@field photo_mode boolean
---@field respawning boolean
---@field settings_menu_lock boolean
---@field despawn_on_leave boolean
---@field unlock_all_components boolean
---@field override_weather boolean

---@alias AI_STATE integer
---| 0 # none
---| 1 # pilots: go to the target. Gunner, designator: aim and fire
---| 2 # helicopter: go there exactly. Plane: gun run
---| 3 # helicopter: gun run

---@alias ANIMAL_TYPE integer
---| 0 # shark
---| 1 # whale
---| 4 # kraken

---@alias AUDIO_MOOD integer
---| 0 # none
---| 1 # main_menu
---| 2 # mood_normal
---| 3 # mood_mission_mid
---| 4 # mood_mission_high

---@alias CREATURE_TYPE integer
---| 0 # badger_common
---| 1 # bear_grizzly
---| 2 # bear_black
---| 3 # bear_polar
---| 4 # chicken_barnevelder
---| 5 # chicken_marans
---| 6 # chicken_orpington_fowl
---| 7 # chicken_sussex_fowl
---| 8 # cow_angus
---| 9 # cow_hereford
---| 10 # cow_highland
---| 11 # cow_holstein
---| 12 # sasquatch
---| 13 # yeti
---| 14 # deer_red_f
---| 15 # deer_red_m
---| 16 # deer_sika_f
---| 17 # deer_sika_m
---| 18 # dog_beagle
---| 19 # dog_border_collie
---| 20 # dog_boxer
---| 21 # dog_corgi
---| 22 # dog_dachschund
---| 23 # dog_dalmatian
---| 24 # dog_dobermann
---| 25 # dog_german_shepherd
---| 26 # dog_greyhound
---| 27 # dog_jack_russell
---| 28 # dog_labrador
---| 29 # dog_newfoundland
---| 30 # dog_pug
---| 31 # dog_shiba
---| 32 # dog_siberian_husky
---| 33 # dog_st_bernard
---| 34 # dog_vizsla
---| 35 # dog_yorkshire_terrier
---| 36 # fox_red
---| 37 # fox_arctic
---| 38 # goat_alpine
---| 39 # goat_bengal
---| 40 # goat_oberhasli
---| 41 # goat_saanen
---| 42 # hare_arctic
---| 43 # hare_irish
---| 44 # hare_mountain
---| 45 # horse_clydesdale
---| 46 # horse_friesian
---| 47 # horse_haflinger
---| 48 # horse_welara
---| 49 # muntjac_f
---| 50 # muntjac_m
---| 51 # penguin_gentoo
---| 52 # pig_angeln_saddleback
---| 53 # pig_old_spot
---| 54 # pig_tamworth
---| 55 # pig_yorkshire
---| 56 # seal_polar
---| 57 # sheep_black_nose
---| 58 # sheep_highlander
---| 59 # sheep_mule
---| 60 # wildcat_scottish
---| 61 # wolf_arctic
---| 62 # wolf_costal
---| 63 # wolf_plains
---| 64 # zombie_male
---| 65 # zombie_male_a
---| 66 # zombie_male_b
---| 67 # zombie_male_c
---| 68 # zombie_male_d
---| 69 # zombie_male_e
---| 70 # zombie_male_f
---| 71 # zombie_male_g
---| 72 # zombie_male_nurse
---| 73 # zombie_male_arctic
---| 74 # zombie_male_firefighter
---| 75 # zombie_male_pilot
---| 76 # zombie_male_police
---| 77 # zombie_male_ranger
---| 78 # zombie_male_scuba
---| 79 # zombie_male_tree_surgeon
---| 80 # zombie_female
---| 81 # zombie_female_a
---| 82 # zombie_female_b
---| 83 # zombie_female_c
---| 84 # zombie_female_d
---| 85 # zombie_female_e
---| 86 # zombie_female_f
---| 87 # zombie_female_arctic
---| 88 # zombie_female_firefighter
---| 89 # zombie_female_hazmat
---| 90 # zombie_female_pilot
---| 91 # zombie_female_pirate
---| 92 # zombie_female_police
---| 93 # zombie_female_safari
---| 94 # zombie_female_sar
---| 95 # zombie_female_scuba
---| 96 # zombie_female_surgeon
---| 97 # buffalo
---| 98 # sheep_bighorn
---| 99 # roadrunner
---| 100 # lion_mountain
---| 101 # crocodile
---| 102 # coyote
---| 103 # gila_monster
---| 104 # tortoise_desert

---@alias EQUIPMENT_TYPE integer
---| 0 # none
---| 1 # diving
---| 2 # firefighter
---| 3 # scuba
---| 4 # parachute [int = {0 = deployed 1 = ready}]
---| 5 # arctic
---| 29 # hazmat
---| 74 # bomb_disposal
---| 75 # chest_rig
---| 76 # black_hawk_vest
---| 77 # plate_vest
---| 78 # armor_vest
---| 79 # space_suit
---| 80 # space_suit_exploration
---| 149 # firefighter_scba
---| 6 # binoculars
---| 7 # cable
---| 8 # compass
---| 9 # defibrillator [int = charges]
---| 10 # fire_extinguisher [float = ammo]
---| 11 # first_aid [int = charges]
---| 12 # flare [int = charges]
---| 13 # flaregun [int = ammo]
---| 14 # flaregun_ammo [int = ammo]
---| 15 # flashlight [float = battery]
---| 16 # hose [int = {0 = hose off 1 = hose on}]
---| 17 # night_vision_binoculars [float = battery]
---| 18 # oxygen_mask [float = oxygen]
---| 19 # radio [int = channel] [float = battery]
---| 20 # radio_signal_locator [float = battery]
---| 21 # remote_control [int = channel] [float = battery]
---| 22 # rope [int = {0 = default length 1 = 1m 2 = 2m 3 = 4m 4 = 8m 5 = 16m}]
---| 23 # strobe_light [int = {0 = off 1 = on}] [float = battery]
---| 24 # strobe_light_infrared [int = {0 = off 1 = on}] [float = battery]
---| 25 # transponder [int = {0 = off 1 = on}] [float = battery]
---| 26 # underwater_welding_torch [float = charge]
---| 27 # welding_torch [float = charge]
---| 28 # coal/ore/ingot
---| 30 # radiation_detector [float = battery]
---| 31 # c4 [int = ammo]
---| 32 # c4_detonator
---| 33 # speargun [int = ammo]
---| 34 # speargun_ammo
---| 35 # pistol [int = ammo]
---| 36 # pistol_ammo
---| 37 # smg [int = ammo]
---| 38 # smg_ammo
---| 39 # rifle [int = ammo]
---| 40 # rifle_ammo
---| 41 # grenade [int = ammo]
---| 42 # machine_gun_ammo_box_k
---| 43 # machine_gun_ammo_box_he
---| 44 # machine_gun_ammo_box_he_frag
---| 45 # machine_gun_ammo_box_ap
---| 46 # machine_gun_ammo_box_i
---| 47 # light_auto_ammo_box_k
---| 48 # light_auto_ammo_box_he
---| 49 # light_auto_ammo_box_he_frag
---| 50 # light_auto_ammo_box_ap
---| 51 # light_auto_ammo_box_i
---| 52 # rotary_auto_ammo_box_k
---| 53 # rotary_auto_ammo_box_he
---| 54 # rotary_auto_ammo_box_he_frag
---| 55 # rotary_auto_ammo_box_ap
---| 56 # rotary_auto_ammo_box_i
---| 57 # heavy_auto_ammo_box_k
---| 58 # heavy_auto_ammo_box_he
---| 59 # heavy_auto_ammo_box_he_frag
---| 60 # heavy_auto_ammo_box_ap
---| 61 # heavy_auto_ammo_box_i
---| 62 # battle_shell_k
---| 63 # battle_shell_he
---| 64 # battle_shell_he_frag
---| 65 # battle_shell_ap
---| 66 # battle_shell_i
---| 67 # artillery_shell_k
---| 68 # artillery_shell_he
---| 69 # artillery_shell_he_frag
---| 70 # artillery_shell_ap
---| 71 # artillery_shell_i
---| 72 # glowstick
---| 73 # dog_whistle
---| 81 # fishing_rod
---| 150 # machine_gun_ammo_box_k_large
---| 151 # machine_gun_ammo_box_he_large
---| 152 # machine_gun_ammo_box_he_frag_large
---| 153 # machine_gun_ammo_box_ap_large
---| 154 # machine_gun_ammo_box_i_large
---| 82 # anchovie [int = fish_state {0 = idle 1 = flee 2 = flop 3 = dead}]
---| 83 # anglerfish
---| 84 # arctic_char
---| 85 # ballan_lizardfish
---| 86 # ballan_wrasse
---| 87 # barreleye_fish
---| 88 # black_bream
---| 89 # black_dragonfish
---| 90 # clown_fish
---| 91 # cod
---| 92 # dolphinfish
---| 93 # gulper_eel
---| 94 # haddock
---| 95 # hake
---| 96 # herring
---| 97 # john_dory
---| 98 # labrus
---| 99 # lanternfish
---| 100 # mackerel
---| 101 # midshipman
)LUA"
R"LUA(---| 102 # perch
---| 103 # pike
---| 104 # pinecone_fish
---| 105 # pollack
---| 106 # red_mullet
---| 107 # rockfish
---| 108 # sablefish
---| 109 # salmon
---| 110 # sardine
---| 111 # scad
---| 112 # sea_bream
---| 113 # sea_halibut
---| 114 # sea_piranha
---| 115 # seabass
---| 116 # slimehead
---| 117 # snapper
---| 118 # snapper_gold
---| 119 # snook
---| 120 # spadefish
---| 121 # trout
---| 122 # tubeshoulders_fish
---| 123 # viperfish
---| 124 # yellowfin_tuna
---| 125 # blue crab
---| 126 # brown_box_crab
---| 127 # coconut_crab
---| 128 # dungeness_crab
---| 129 # furry_lobster
---| 130 # homarus_americanus (Atlantic Lobster)
---| 131 # homarus_gammarus (Common Lobster)
---| 132 # horseshoe_crab
---| 133 # jasus_edwardsii (Red Rock Lobster)
---| 134 # jasus_lalandii (Cape Rock Lobster)
---| 135 # jonah_crab
---| 136 # king_crab
---| 137 # mud_crab
---| 138 # munida_lobster
---| 139 # ornate_rock_lobster
---| 140 # panulirus_interruptus
---| 141 # red_king_crab
---| 142 # reef_lobster
---| 143 # slipper_lobster
---| 144 # snow_crab
---| 145 # southern_rock_lobster
---| 146 # spider_crab
---| 147 # spiny_lobster
---| 148 # stone_crab

---@alias FLUID_TYPE integer
---| 0 # fresh water
---| 1 # diesel
---| 2 # jet fuel
---| 3 # air
---| 4 # exhaust
---| 5 # oil
---| 6 # sea water
---| 7 # steam
---| 8 # slurry
---| 9 # saturated slurry
---| 10 # oxygen
---| 11 # nitrogen
---| 12 # hydrogen

---@alias LABEL_TYPE integer
---| 0 # none
---| 1 # cross
---| 2 # wreckage
---| 3 # terminal
---| 4 # military
---| 5 # heritage
---| 6 # rig
---| 7 # industrial
---| 8 # hospital
---| 9 # science
---| 10 # airport
---| 11 # coastguard
---| 12 # lighthouse
---| 13 # fuel
---| 14 # fuel_sell
---| 15 # hospital_ship
---| 16 # refuel_plane
---| 17 # ore
---| 18 # ingot
---| 19 # fish
---| 20 # dollar

---@alias MARKER_TYPE integer
---| 0 # delivery_target
---| 1 # survivor
---| 2 # object
---| 3 # waypoint
---| 4 # tutorial
---| 5 # fire
---| 6 # shark
---| 7 # ice
---| 8 # search_radius
---| 9 # flag_1
---| 10 # flag_2
---| 11 # house
---| 12 # car
---| 13 # plane
---| 14 # tank
---| 15 # heli
---| 16 # ship
---| 17 # boat
---| 18 # attack
---| 19 # defend

---@alias NOTIFICATION_TYPE integer
---| 0 # new_mission
---| 1 # new_mission_critical
---| 2 # failed_mission
---| 3 # failed_mission_critical
---| 4 # complete_mission
---| 5 # network_connect
---| 6 # network_disconnect
---| 7 # network_info
---| 8 # chat_message
---| 9 # rewards
---| 10 # network_info_critical
---| 11 # research_complete

---@alias OBJECT_TYPE integer
---| 0 # none
---| 1 # character
---| 2 # crate_small
---| 3 # collectable (Not spawnable)
---| 4 # basketball
---| 5 # television
---| 6 # barrel
---| 7 # schematic (Not spawnable)
---| 8 # debris (Not spawnable)
---| 9 # chair
---| 10 # trolley_food
---| 11 # trolley_med
---| 12 # clothing (Not spawnable)
---| 13 # office_chair
---| 14 # book
---| 15 # bottle
---| 16 # fryingpan
---| 17 # mug
---| 18 # saucepan
---| 19 # stool
---| 20 # telescope
---| 21 # log
---| 22 # bin
---| 23 # book_2
---| 24 # loot
---| 25 # blue_barrel
---| 26 # buoyancy_ring
---| 27 # container
---| 28 # gas_canister
---| 29 # pallet
---| 30 # storage_bin
---| 31 # fire_extinguisher
---| 32 # trolley_tool
---| 33 # cafetiere
---| 34 # drawers_tools
---| 35 # glass
---| 36 # microwave
---| 37 # plate
---| 38 # box_closed
---| 39 # box_open
---| 40 # desk_lamp
---| 41 # eraser_board
---| 42 # folder
---| 43 # funnel
---| 44 # lamp
---| 45 # microscope
---| 46 # notebook
---| 47 # pen_marker
---| 48 # pencil
---| 49 # scales
---| 50 # science_beaker
---| 51 # science_cylinder
---| 52 # science_flask
---| 53 # tub_1
---| 54 # tub_2
---| 55 # filestack
---| 56 # barrel_toxic
---| 57 # flare
---| 58 # fire
---| 59 # animal
---| 60 # map_label (Not spawnable)
---| 61 # iceberg (Not spawnable)
---| 62 # gun_flare
---| 63 # vehicle_flare
---| 64 # ammo_shell
---| 65 # binoculars
---| 66 # C4
---| 67 # grenade
---| 68 # vehicle_chaff
---| 69 # coal/resource
---| 70 # meteorite
---| 71 # glowstick
---| 72 # creature
---| 73 # drill_rod
---| 74 # fishing_lure (Not spawnable)
---| 75 # fishing_hook (Not spawnable)

---@alias OUTFIT_TYPE integer
---| 0 # none
---| 1 # worker
---| 2 # fishing
---| 3 # waiter
---| 4 # swimsuit
---| 5 # military
---| 6 # office
---| 7 # police
---| 8 # science
---| 9 # medical
---| 10 # wetsuit
---| 11 # civilian

---@alias POSITION_TYPE integer
---| 0 # fixed
---| 1 # vehicle
---| 2 # object

---@alias RESOURCE_TYPE integer
---| 0 # coal
---| 1 # iron
---| 2 # aluminium
---| 3 # gold
---| 4 # gold_dirt
---| 5 # uranium
---| 6 # ingot_iron
---| 7 # ingot_steel
---| 8 # ingot_aluminium
---| 9 # ingot_gold_impure
---| 10 # ingot_gold
---| 11 # ingot_uranium
---| 12 # solid_propellant
---| 13 # anchovie
---| 14 # anglerfish
---| 15 # arctic_char
---| 16 # ballan_lizardfish
---| 17 # ballan_wrasse
---| 18 # barreleye_fish
---| 19 # black_bream
---| 20 # black_dragonfish
---| 21 # clown_fish
---| 22 # cod
---| 23 # dolphinfish
---| 24 # gulper_eel
---| 25 # haddock
---| 26 # hake
---| 27 # herring
---| 28 # john_dory
---| 29 # labrus
---| 30 # lanternfish
---| 31 # mackerel
---| 32 # midshipman
---| 33 # perch
---| 34 # pike
---| 35 # pinecone_fish
---| 36 # pollock
---| 37 # red_mullet
---| 38 # rockfish
---| 39 # sablefish
---| 40 # salmon
---| 41 # sardine
---| 42 # scad
---| 43 # sea_bream
---| 44 # sea_halibut
---| 45 # sea_piranha
---| 46 # seabass
---| 47 # slimehead
---| 48 # snapper
---| 49 # snapper_gold
---| 50 # snook
---| 51 # spadefish
---| 52 # trout
---| 53 # tubeshoulders_fish
---| 54 # viperfish
---| 55 # yellowfin_tuna
---| 56 # blue crab
---| 57 # brown_box_crab
---| 58 # coconut_crab
---| 59 # dungeness_crab
---| 60 # furry_lobster
---| 61 # homarus_americanus (Atlantic Lobster)
---| 62 # homarus_gammarus (Common Lobster)
---| 63 # horseshoe_crab
---| 64 # jasus_edwardsii (Red Rock Lobster)
---| 65 # jasus_lalandii (Cape Rock Lobster)
---| 66 # jonah_crab
---| 67 # king_crab
---| 68 # mud_crab
---| 69 # munida_lobster
---| 70 # ornate_rock_lobster
---| 71 # panulirus_interruptus
---| 72 # red_king_crab
---| 73 # reef_lobster
---| 74 # slipper_lobster
---| 75 # snow_crab
---| 76 # southern_rock_lobster
---| 77 # spider_crab
---| 78 # spiny_lobster
---| 79 # stone_crab

---@alias ROPE_TYPE integer
---| 0 # rope
---| 1 # hose
---| 2 # electric cable
---| 4 # suspension cable
---| 6 # Fishing line

---@alias SLOT_NUMBER integer
---| 1 # large slot
---| 2 # small slot
---| 3 # small slot
---| 4 # small slot
---| 5 # small slot
---| 6 # small slot
---| 7 # small slot
---| 8 # small slot
---| 9 # small slot
---| 10 # outfit

---@alias ZONE_TYPE integer
---| 0 # box
---| 1 # sphere
---| 2 # radius

---@alias GAME_SETTING string
---| "third_person"
---| "third_person_vehicle"
---| "vehicle_damage"
---| "player_damage"
---| "npc_damage"
---| "sharks"
---| "fast_travel"
---| "teleport_vehicle"
---| "rogue_mode"
---| "auto_refuel"
---| "megalodon"
---| "map_show_players"
---| "map_show_vehicles"
---| "show_3d_waypoints"
---| "show_name_plates"
---| "day_length"
---| "infinite_money"
---| "settings_menu"
---| "unlock_all_islands"
---| "infinite_batteries"
---| "infinite_fuel"
---| "engine_overheating"
---| "no_clip"
---| "map_teleport"
---| "cleanup_vehicle"
---| "clear_fow"
---| "vehicle_spawning"
---| "photo_mode"
---| "respawning"
---| "settings_menu_lock"
---| "despawn_on_leave"
---| "unlock_all_components"
---| "override_weather"

---Everything in this table is saved with the world.
---@type table
g_savedata = {}
server = {}
matrix = {}
property = {}
---Writes to the game's debug output.
---@param text any
function debug.log(text) end
---Metres between two places.
---@param matrix1 SWMatrix
---@param matrix2 SWMatrix
---@return number dist
function matrix.distance(matrix1, matrix2) end
---A matrix that changes nothing.
---@return SWMatrix out_matrix
function matrix.identity() end
---The opposite of a matrix. multiply(a, invert(b)) gives a as seen from b.
---@param matrix1 SWMatrix
---@return SWMatrix out_matrix
function matrix.invert(matrix1) end
---Both together. The right one is done first.
---@param matrix1 SWMatrix
---@param matrix2 SWMatrix
---@return SWMatrix out_matrix
function matrix.multiply(matrix1, matrix2) end
---Moves a point by a matrix. w is 1 for a place, 0 for a direction.
---@param matrix1 SWMatrix
---@param x number
---@param y number
---@param z number
---@param w number
---@return number out_x
---@return number out_y
---@return number out_z
---@return number out_w
function matrix.multiplyXYZW(matrix1, x, y, z, w) end
---The place in a matrix.
---@param matrix1 SWMatrix
---@return number x
---@return number y
---@return number z
function matrix.position(matrix1) end
---Turns towards a direction on the map.
---@param x number
---@param z number
---@return number out_rotation
function matrix.rotationToFaceXZ(x, z) end
---Turns around x.
---@param radians number
---@return SWMatrix out_matrix
function matrix.rotationX(radians) end
---Turns around y, the vertical axis.
---@param radians number
---@return SWMatrix out_matrix
function matrix.rotationY(radians) end
---Turns around z.
---@param radians number
---@return SWMatrix out_matrix
function matrix.rotationZ(radians) end
---A matrix for this place, without turning.
---@param x number
---@param y number
---@param z number
---@return SWMatrix out_matrix
function matrix.translation(x, y, z) end
---Swaps rows and columns.
---@param matrix1 SWMatrix
---@return SWMatrix out_matrix
function matrix.transpose(matrix1) end
---A switch in the settings of the addon when a world is made. Call it in g_savedata, outside of all functions.
---@param text string
---@param default_value any
---@return any value
function property.checkbox(text, default_value) end
---A slider in the settings of the addon when a world is made. Call it in g_savedata, outside of all functions.
---@param text string
---@param min number
---@param max number
---@param increment number
---@param default_value any
---@return any value
function property.slider(text, min, max, increment, default_value) end
---Makes a player an admin.
---@param peer_id integer
function server.addAdmin(peer_id) end
---Gives a player the right to use the workbenches and more.
---@param peer_id integer
function server.addAuth(peer_id) end
---Damages a vehicle around one of its voxels.
---@param vehicle_id integer
---@param damage number
---@param voxel_x integer
---@param voxel_y integer
---@param voxel_z integer
---@param radius number
---@return boolean is_success
function server.addDamage(vehicle_id, damage, voxel_x, voxel_y, voxel_z, radius) end
---Puts a text label on the map.
---@param peer_id integer a player, or -1 for everybody
---@param ui_id integer
---@param LABEL_TYPE LABEL_TYPE
---@param name string
---@param x number
---@param z number
---@param r number
---@param g number
---@param b number
---@param a number
function server.addMapLabel(peer_id, ui_id, LABEL_TYPE, name, x, z, r, g, b, a) end
---Draws a line on the map.
---@param peer_id integer a player, or -1 for everybody
---@param ui_id integer
---@param start_matrix SWMatrix
---@param end_matrix SWMatrix
---@param width number
---@param r number
---@param g number
---@param b number
---@param a number
function server.addMapLine(peer_id, ui_id, start_matrix, end_matrix, width, r, g, b, a) end
---Puts a marker on the map. It can follow a vehicle or an object.
---@param peer_id integer a player, or -1 for everybody
---@param ui_id integer
---@param POSITION_TYPE POSITION_TYPE
---@param MARKER_TYPE MARKER_TYPE
---@param x number
---@param z number
---@param parent_local_x number
---@param parent_local_z number
---@param vehicle_id integer
---@param object_id integer
---@param label string
---@param radius number
---@param hover_label string
---@param r number
---@param g number
---@param b number
---@param a number
)LUA"
R"LUA(function server.addMapObject(peer_id, ui_id, POSITION_TYPE, MARKER_TYPE, x, z, parent_local_x, parent_local_z, vehicle_id, object_id, label, radius, hover_label, r, g, b, a) end
---Writes to the chat. To everybody without a peer_id, or with -1.
---@param name string
---@param message string
---@param peer_id integer? a player, or -1 for everybody
function server.announce(name, message, peer_id) end
---Bans a player.
---@param peer_id integer
function server.banPlayer(peer_id) end
---Ends tsunamis and whirlpools.
function server.cancelGerstner() end
---Removes all vehicles that players spawned.
function server.cleanVehicles() end
---Takes all oil out of the sea.
function server.clearOilSpill() end
---Takes all radiation out of the world.
function server.clearRadiation() end
---Runs a chat command, such as "?save test".
---@param message string
function server.command(message) end
---Removes a character, animal or object. Not instant: once no player is near.
---@param object_id integer
---@param is_instant boolean true: right away
---@return boolean is_success
function server.despawnObject(object_id, is_instant) end
---Removes a vehicle. Not instant: once no player is near.
---@param vehicle_id integer
---@param is_instant boolean true: right away
---@return boolean is_success
function server.despawnVehicle(vehicle_id, is_instant) end
---Removes all vehicles of a group. Not instant: once no player is near.
---@param group_id integer
---@param is_instant boolean true: right away
---@return boolean is_success
function server.despawnVehicleGroup(group_id, is_instant) end
---Whether the host has the Industrial Frontier DLC.
---@return boolean is_enabled
function server.dlcArid() end
---Whether the host has the Space DLC.
---@return boolean is_enabled
function server.dlcSpace() end
---Whether the host has the Search and Destroy DLC.
---@return boolean is_enabled
function server.dlcWeapons() end
---What the AI in a seat is after.
---@param object_id integer
---@return SWTarget data
function server.getAITarget(object_id) end
---Number of addons in this world.
---@return integer count
function server.getAddonCount() end
---Name and size of an addon.
---@param addon_index integer
---@return SWAddon data
function server.getAddonData(addon_index) end
---Index of an addon by its name. Of this addon if you give none.
---@param name string?
---@return integer addon_index
---@return boolean is_success
function server.getAddonIndex(name) end
---Folder of an addon.
---@param addon_name string
---@param is_rom boolean
---@return string path
---@return boolean is_success
function server.getAddonPath(addon_name, is_rom) end
---The same place seen from space, where the planets are.
---@param transform_matrix SWMatrix
---@return SWMatrix astronomy_transform_matrix
function server.getAstroPos(transform_matrix) end
---Another name for getObjectData.
---@param object_id integer
---@return SWObject data
function server.getCharacterData(object_id) end
---What a character carries in one of its slots.
---@param object_id integer
---@param SLOT_NUMBER SLOT_NUMBER
---@return EQUIPMENT_TYPE data
---@return boolean is_success
function server.getCharacterItem(object_id, SLOT_NUMBER) end
---The vehicle a character sits in.
---@param object_id integer
---@return integer vehicle_id
---@return boolean is_success
function server.getCharacterVehicle(object_id) end
---Money of the players.
---@return number amount
function server.getCurrency() end
---Day, month and year in the game.
---@return number d
---@return number m
---@return number y
function server.getDate() end
---Days since the world began.
---@return number days_survived
function server.getDateValue() end
---Whether a fire burns.
---@param object_id integer
---@return boolean is_lit
---@return boolean is_success
function server.getFireData(object_id) end
---Name and price of every fish.
---@return SWFish[] data
function server.getFishData() end
---Places with many fish.
---@return SWHotspot[] data
function server.getFishHotspots() end
---All settings of the world, for example server.getGameSettings().third_person.
---@return SWSettings data
function server.getGameSettings() end
---One object of a location in an addon.
---@param addon_index integer
---@param location_index integer
---@param component_index integer
---@return SWComponent data
---@return boolean is_success
function server.getLocationComponentData(addon_index, location_index, component_index) end
---One location of an addon.
---@param addon_index integer
---@param location_index integer
---@return SWLocation data
---@return boolean is_success
function server.getLocationData(addon_index, location_index) end
---Index of a location by its name.
---@param addon_index integer
---@param name string
---@return integer location_index
---@return boolean is_success
function server.getLocationIndex(addon_index, name) end
---A new number for markers, labels, lines and popups. With it you can remove them later.
---@return integer ui_id
function server.getMapID() end
---Health, name and state of a character or object. nil if it is not there.
---@param object_id integer
---@return SWObject data
function server.getObjectData(object_id) end
---Where a character or object is.
---@param object_id integer
---@return SWMatrix transform_matrix
---@return boolean is_success
function server.getObjectPos(object_id) end
---Whether it is loaded, which means near a player.
---@param object_id integer
---@return boolean is_simulating
---@return boolean is_success
function server.getObjectSimulating(object_id) end
---Height of the sea floor at a place.
---@param transform_matrix SWMatrix
---@return number height
function server.getOceanFloor(transform_matrix) end
---A random place in the open sea, within a range.
---@param transform_matrix SWMatrix
---@param min_search_range number
---@param max_search_range number
---@return SWMatrix transform_matrix
---@return boolean is_success
function server.getOceanTransform(transform_matrix, min_search_range, max_search_range) end
---All oil deposits of the world.
---@return SWOil[] data
function server.getOilDeposits() end
---Oil on the water at a place.
---@param transform_matrix SWMatrix
---@return number oil_amount
function server.getOilSpill(transform_matrix) end
---object_id of the character of a player.
---@param peer_id integer
---@return integer object_id
---@return boolean is_success
function server.getPlayerCharacterID(peer_id) end
---Direction a player looks in.
---@param peer_id integer
---@return number x
---@return number y
---@return number z
---@return boolean is_success
function server.getPlayerLookDirection(peer_id) end
---Name of a player.
---@param peer_id integer
---@return string name
---@return boolean is_success
function server.getPlayerName(peer_id) end
---Where a player is.
---@param peer_id integer
---@return SWMatrix transform_matrix
---@return boolean is_success
function server.getPlayerPos(peer_id) end
---Everybody in the world.
---@return SWPlayer[] data
function server.getPlayers() end
---The game has this function, but its help does not describe it.
---@param ... any
---@return any
function server.getPlaylistCount(...) end
---The game has this function, but its help does not describe it.
---@param ... any
---@return any
function server.getPlaylistData(...) end
---The game has this function, but its help does not describe it.
---@param ... any
---@return any
function server.getPlaylistIndexByName(...) end
---The game has this function, but its help does not describe it.
---@param ... any
---@return any
function server.getPlaylistIndexCurrent(...) end
---The game has this function, but its help does not describe it.
---@param ... any
---@return any
function server.getPlaylistPath(...) end
---Research points of the players.
---@return number amount
function server.getResearchPoints() end
---The holiday event: 0 none, 1 Halloween, 2 Christmas.
---@return integer data
function server.getSeasonalEvent() end
---The game has this function, but its help does not describe it.
---@param ... any
---@return any
function server.getStartIsland(...) end
---The tile this world began on.
---@return SWTile data
function server.getStartTile() end
---The map tile at a place.
---@param transform_matrix SWMatrix
---@return SWTile data
---@return boolean is_success
function server.getTile(transform_matrix) end
---What is stored at a purchased tile.
---@param transform_matrix SWMatrix
---@return number coal
---@return number uranium
---@return number diesel
---@return number jet_fuel
---@return number solid_propellant
function server.getTileInventory(transform_matrix) end
---Whether the players own the tile.
---@param transform_matrix SWMatrix
---@return boolean is_purchased
function server.getTilePurchased(transform_matrix) end
---The nearest tile with this name.
---@param transform_matrix SWMatrix
---@param tile_name string
---@param search_radius number?
---@return SWMatrix transform_matrix
---@return boolean is_success
function server.getTileTransform(transform_matrix, tile_name, search_radius) end
---Time of day.
---@return SWClock data
function server.getTime() end
---Clock of the PC in milliseconds, for measuring how long something takes.
---@return number system_time
function server.getTimeMillisec() end
---Whether the tutorial is done.
---@return boolean tutorial_completed
function server.getTutorial() end
---A battery, by its name or by its voxel.
---@param vehicle_id integer
---@param voxel_x integer
---@param voxel_y integer
---@param voxel_z integer
---@return SWBattery data
---@return boolean is_success
function server.getVehicleBattery(vehicle_id, voxel_x, voxel_y, voxel_z) end
---A button, by its name or by its voxel.
---@param vehicle_id integer
---@param voxel_x integer
---@param voxel_y integer
---@param voxel_z integer
---@return SWButton data
---@return boolean is_success
function server.getVehicleButton(vehicle_id, voxel_x, voxel_y, voxel_z) end
---All signs, seats, buttons, dials, tanks, batteries, hoppers, guns and rope hooks. Only while the vehicle is loaded.
---@param vehicle_id integer
---@return SWVehicleParts data
---@return boolean is_success
function server.getVehicleComponents(vehicle_id) end
---Name, tags, group, authors and state of a vehicle.
---@param vehicle_id integer
---@return SWVehicle data
---@return boolean is_success
function server.getVehicleData(vehicle_id) end
---A dial, by its name or by its voxel. The simplest way to get a number out of a vehicle.
---@param vehicle_id integer
---@param voxel_x integer
---@param voxel_y integer
---@param voxel_z integer
---@return SWDial data
---@return boolean is_success
function server.getVehicleDial(vehicle_id, voxel_x, voxel_y, voxel_z) end
---Number of burning surfaces.
---@param vehicle_id integer
---@return integer surface_count
---@return boolean is_success
function server.getVehicleFireCount(vehicle_id) end
---All vehicles of a group.
---@param group_id integer
---@return integer[] data
---@return boolean is_success
function server.getVehicleGroup(group_id) end
---A hopper, by its name or by its voxel.
---@param vehicle_id integer
---@param voxel_x integer
---@param voxel_y integer
---@param voxel_z integer
---@return SWHopper data
---@return boolean is_success
function server.getVehicleHopper(vehicle_id, voxel_x, voxel_y, voxel_z) end
---Whether a vehicle runs on this PC.
---@param vehicle_id integer
---@return boolean is_local
---@return boolean is_success
function server.getVehicleLocal(vehicle_id) end
---Where a vehicle is, or one of its voxels.
---@param vehicle_id integer
---@param voxel_x integer?
---@param voxel_y integer?
---@param voxel_z integer?
---@return SWMatrix transform_matrix
---@return boolean is_success
function server.getVehiclePos(vehicle_id, voxel_x, voxel_y, voxel_z) end
---A rope hook, by its name or by its voxel.
---@param vehicle_id integer
---@param voxel_x integer
---@param voxel_y integer
---@param voxel_z integer
---@return SWPart data
)LUA"
R"LUA(---@return boolean is_success
function server.getVehicleRopeHook(vehicle_id, voxel_x, voxel_y, voxel_z) end
---A seat and who sits in it, by its name or by its voxel.
---@param vehicle_id integer
---@param voxel_x integer
---@param voxel_y integer
---@param voxel_z integer
---@return SWSeat data
---@return boolean is_success
function server.getVehicleSeat(vehicle_id, voxel_x, voxel_y, voxel_z) end
---A sign, by its name or by its voxel.
---@param vehicle_id integer
---@param voxel_x integer
---@param voxel_y integer
---@param voxel_z integer
---@return SWPart data
---@return boolean is_success
function server.getVehicleSign(vehicle_id, voxel_x, voxel_y, voxel_z) end
---Whether it is loaded, which means near a player.
---@param vehicle_id integer
---@return boolean is_simulating
---@return boolean is_success
function server.getVehicleSimulating(vehicle_id) end
---A tank and what is in it, by its name or by its voxel.
---@param vehicle_id integer
---@param voxel_x integer
---@param voxel_y integer
---@param voxel_z integer
---@return SWTank data
---@return boolean is_success
function server.getVehicleTank(vehicle_id, voxel_x, voxel_y, voxel_z) end
---A weapon and its ammo, by its name or by its voxel.
---@param vehicle_id integer
---@param voxel_x integer
---@param voxel_y integer
---@param voxel_z integer
---@return SWWeapon data
---@return boolean is_success
function server.getVehicleWeapon(vehicle_id, voxel_x, voxel_y, voxel_z) end
---All vehicles with this name.
---@param name string
---@return integer[] data
---@return boolean is_success
function server.getVehiclesByName(name) end
---Whether the video tutorial is done.
---@return boolean video_tutorial_completed
function server.getVideoTutorial() end
---All volcanoes.
---@return SWVolcano[] data
function server.getVolcanos() end
---Weather at a place.
---@param transform_matrix SWMatrix
---@return SWWeather data
function server.getWeather(transform_matrix) end
---All zones of the active addons, or those with all of these tags.
---@param tags string?
---@return SWZone[] data
function server.getZones(tags) end
---Sends an HTTP request to a program on the PC of the host. The answer comes in httpReply.
---@param port integer
---@param request string
function server.httpGet(port, request) end
---Whether the game runs in developer mode.
---@return boolean is_dev
function server.isDev() end
---Whether a place is inside a box.
---@param matrix_object SWMatrix
---@param matrix_zone SWMatrix
---@param zone_size_x number
---@param zone_size_y number
---@param zone_size_z number
---@return boolean is_in_area
function server.isInTransformArea(matrix_object, matrix_zone, zone_size_x, zone_size_y, zone_size_z) end
---Whether a place is inside a zone.
---@param transform_matrix SWMatrix
---@param zone_display_name string
---@return boolean is_in_zone
---@return boolean is_success
function server.isInZone(transform_matrix, zone_display_name) end
---Whether there is room for a box of this size.
---@param transform_matrix SWMatrix
---@param x number
---@param y number
---@param z number
---@return boolean is_success
function server.isLocationClear(transform_matrix, x, y, z) end
---Throws a player out.
---@param peer_id integer
function server.kickPlayer(peer_id) end
---Kills a character.
---@param object_id integer
function server.killCharacter(object_id) end
---Moves all vehicles of a group without loading them again.
---@param group_id integer
---@param transform_matrix SWMatrix
---@return boolean is_success
function server.moveGroup(group_id, transform_matrix) end
---Like moveGroup, to a free spot nearby.
---@param group_id integer
---@param transform_matrix SWMatrix
---@return boolean is_success
---@return SWMatrix result_matrix
function server.moveGroupSafe(group_id, transform_matrix) end
---Moves a vehicle without loading it again.
---@param vehicle_id integer
---@param transform_matrix SWMatrix
---@return boolean is_success
function server.moveVehicle(vehicle_id, transform_matrix) end
---Like moveVehicle, to a free spot nearby.
---@param vehicle_id integer
---@param transform_matrix SWMatrix
---@return boolean is_success
---@return SWMatrix result_matrix
function server.moveVehicleSafe(vehicle_id, transform_matrix) end
---Shows a notification. To everybody with -1.
---@param peer_id integer a player, or -1 for everybody
---@param title string
---@param message string
---@param NOTIFICATION_TYPE NOTIFICATION_TYPE
function server.notify(peer_id, title, message, NOTIFICATION_TYPE) end
---A way across the sea, by the tags of the path nodes, such as "ocean_path".
---@param matrix_start SWMatrix
---@param matrix_end SWMatrix
---@param required_tags string
---@param avoided_tags string
---@return SWPlace[] data
function server.pathfind(matrix_start, matrix_end, required_tags, avoided_tags) end
---A way across the sea for ships.
---@param matrix_start SWMatrix
---@param matrix_end SWMatrix
---@return SWPlace[] data
function server.pathfindOcean(matrix_start, matrix_end) end
---Presses a button. Only while the vehicle is loaded.
---@param vehicle_id integer
---@param button_name string
function server.pressVehicleButton(vehicle_id, button_name) end
---Takes the admin right away.
---@param peer_id integer
function server.removeAdmin(peer_id) end
---Takes the right to use the workbenches away.
---@param peer_id integer
function server.removeAuth(peer_id) end
---Removes every marker, label and line with this ui_id.
---@param peer_id integer a player, or -1 for everybody
---@param ui_id integer
function server.removeMapID(peer_id, ui_id) end
---Removes a label.
---@param peer_id integer a player, or -1 for everybody
---@param ui_id integer
function server.removeMapLabel(peer_id, ui_id) end
---Removes a line.
---@param peer_id integer a player, or -1 for everybody
---@param ui_id integer
function server.removeMapLine(peer_id, ui_id) end
---Removes a marker.
---@param peer_id integer a player, or -1 for everybody
---@param ui_id integer
function server.removeMapObject(peer_id, ui_id) end
---Removes a popup.
---@param peer_id integer a player, or -1 for everybody
---@param ui_id integer
function server.removePopup(peer_id, ui_id) end
---Repairs and refills a vehicle, as if it was just spawned.
---@param vehicle_id integer
---@return boolean is_success
function server.resetVehicleState(vehicle_id) end
---Brings a character back to life.
---@param object_id integer
function server.reviveCharacter(object_id) end
---Saves the world.
---@param save_name string?
function server.save(save_name) end
---Whether this character attacks a team.
---@param character_id integer
---@param team integer
---@param is_target boolean
function server.setAICharacterTargetTeam(character_id, team, is_target) end
---Team of a character.
---@param character_id integer
---@param team integer
function server.setAICharacterTeam(character_id, team) end
---What the AI in a seat does. The meaning depends on the seat.
---@param object_id integer
---@param AI_STATE AI_STATE
function server.setAIState(object_id, AI_STATE) end
---Where the AI goes.
---@param object_id integer
---@param matrix_destination SWMatrix
function server.setAITarget(object_id, matrix_destination) end
---Character the AI aims at.
---@param object_id integer
---@param target_object_id integer
function server.setAITargetCharacter(object_id, target_object_id) end
---Vehicle the AI aims at. -1 for none.
---@param object_id integer
---@param target_vehicle_id integer
function server.setAITargetVehicle(object_id, target_vehicle_id) end
---Team of a vehicle.
---@param vehicle_id integer
---@param team integer
function server.setAIVehicleTeam(vehicle_id, team) end
---Music for a player.
---@param peer_id integer a player, or -1 for everybody
---@param AUDIO_MOOD AUDIO_MOOD
function server.setAudioMood(peer_id, AUDIO_MOOD) end
---Health of a character, and whether it can be used and moves by itself.
---@param object_id integer
---@param hp number
---@param is_interactable boolean
---@param is_ai boolean
function server.setCharacterData(object_id, hp, is_interactable, is_ai) end
---Puts something into a slot of a character.
---@param object_id integer
---@param SLOT_NUMBER SLOT_NUMBER
---@param EQUIPMENT_TYPE EQUIPMENT_TYPE
---@param is_active boolean
---@param integer_value number?
---@param float_value number?
---@return boolean is_success
function server.setCharacterItem(object_id, SLOT_NUMBER, EQUIPMENT_TYPE, is_active, integer_value, float_value) end
---Puts a character into a seat.
---@param object_id integer
---@param vehicle_id integer
---@param seat_name string
function server.setCharacterSeated(object_id, vehicle_id, seat_name) end
---Text shown when somebody looks at the character.
---@param object_id integer
---@param display_name string
---@return boolean is_success
function server.setCharacterTooltip(object_id, display_name) end
---Sends an animal to a place.
---@param object_id integer
---@param transform_matrix SWMatrix
---@return boolean is_success
function server.setCreatureMoveTarget(object_id, transform_matrix) end
---Puts an animal into a seat.
---@param object_id integer
---@param vehicle_id integer
---@param seat_name string
function server.setCreatureSeated(object_id, vehicle_id, seat_name) end
---Text shown when somebody looks at the animal.
---@param object_id integer
---@param display_name string
---@return boolean is_success
function server.setCreatureTooltip(object_id, display_name) end
---Sets money and research points.
---@param money number
---@param research_points number
function server.setCurrency(money, research_points) end
---Lights a fire or puts it out.
---@param object_id integer
---@param is_lit boolean
---@param is_explosive boolean
function server.setFireData(object_id, is_lit, is_explosive) end
---Changes a setting of the world.
---@param GAME_SETTING GAME_SETTING
---@param value any
function server.setGameSetting(GAME_SETTING, value) end
---Moves all vehicles of a group. They are loaded again there.
---@param group_id integer
---@param transform_matrix SWMatrix
---@return boolean is_success
function server.setGroupPos(group_id, transform_matrix) end
---Like setGroupPos, to a free spot nearby.
---@param group_id integer
---@param transform_matrix SWMatrix
---@return boolean is_success
---@return SWMatrix result_matrix
function server.setGroupPosSafe(group_id, transform_matrix) end
---Moves a character or object.
---@param object_id integer
---@param transform_matrix SWMatrix
---@return boolean is_success
function server.setObjectPos(object_id, transform_matrix) end
---Sets the oil on the water at a place.
---@param transform_matrix SWMatrix
---@param amount number
function server.setOilSpill(transform_matrix, amount) end
---Moves a player.
---@param peer_id integer
---@param transform_matrix SWMatrix
function server.setPlayerPos(peer_id, transform_matrix) end
---A text floating in the world, for one player or with -1 for everybody. With parents it follows a vehicle or object.
---@param peer_id integer a player, or -1 for everybody
---@param ui_id integer
---@param name string
---@param is_show boolean
---@param text string
---@param x number
---@param y number
---@param z number
---@param render_distance number
---@param vehicle_parent_id integer?
---@param object_parent_id integer?
function server.setPopup(peer_id, ui_id, name, is_show, text, x, y, z, render_distance, vehicle_parent_id, object_parent_id) end
---A text fixed on the screen. -1 to 1 from the middle.
---@param peer_id integer a player, or -1 for everybody
---@param ui_id integer
---@param name string
---@param is_show boolean
---@param text string
---@param horizontal_offset number
---@param vertical_offset number
function server.setPopupScreen(peer_id, ui_id, name, is_show, text, horizontal_offset, vertical_offset) end
---Puts a character into a seat.
---@param object_id integer
---@param vehicle_id integer
---@param seat_name string
function server.setSeated(object_id, vehicle_id, seat_name) end
)LUA"
R"LUA(---Sets what is stored at a purchased tile.
---@param transform_matrix SWMatrix
---@param coal number
---@param uranium number
---@param diesel number
---@param jet_fuel number
---@param solid_propellant number
function server.setTileInventory(transform_matrix, coal, uranium, diesel, jet_fuel, solid_propellant) end
---Marks the tutorial as done.
function server.setTutorial() end
---Charge of a battery, by its name or by its voxel, 0 to 1.
---@param vehicle_id integer
---@param voxel_x integer
---@param voxel_y integer
---@param voxel_z integer
---@param amount number
function server.setVehicleBattery(vehicle_id, voxel_x, voxel_y, voxel_z, amount) end
---Whether the vehicle can be brought back to a workbench.
---@param vehicle_id integer
---@param is_editable boolean
---@return boolean is_success
function server.setVehicleEditable(vehicle_id, is_editable) end
---Fills a hopper.
---@param vehicle_id integer
---@param hopper_name string
---@param amount number
---@param RESOURCE_TYPE RESOURCE_TYPE
function server.setVehicleHopper(vehicle_id, hopper_name, amount, RESOURCE_TYPE) end
---Whether the vehicle can be damaged.
---@param vehicle_id integer
---@param is_invulnerable boolean
---@return boolean is_success
function server.setVehicleInvulnerable(vehicle_id, is_invulnerable) end
---Types into a keypad, by its name or by its voxel. The simplest way to get a number into a vehicle.
---@param vehicle_id integer
---@param voxel_x integer
---@param voxel_y integer
---@param voxel_z integer
---@param value any
---@param value2 number?
function server.setVehicleKeypad(vehicle_id, voxel_x, voxel_y, voxel_z, value, value2) end
---Moves a vehicle. It is loaded again there.
---@param vehicle_id integer
---@param transform_matrix SWMatrix
---@return boolean is_success
function server.setVehiclePos(vehicle_id, transform_matrix) end
---Like setVehiclePos, to a free spot nearby.
---@param vehicle_id integer
---@param transform_matrix SWMatrix
---@return boolean is_success
---@return SWMatrix result_matrix
function server.setVehiclePosSafe(vehicle_id, transform_matrix) end
---Presses the controls of a seat, by its name or by its voxel.
---@param vehicle_id integer
---@param voxel_x integer
---@param voxel_y integer
---@param voxel_z integer
---@param axis_w number
---@param axis_d number
---@param axis_up number
---@param axis_right number
---@param button1 boolean
---@param button2 boolean
---@param button3 boolean
---@param button4 boolean
---@param button5 boolean
---@param button6 boolean
---@param trigger boolean
function server.setVehicleSeat(vehicle_id, voxel_x, voxel_y, voxel_z, axis_w, axis_d, axis_up, axis_right, button1, button2, button3, button4, button5, button6, trigger) end
---Whether the map shows the vehicle.
---@param vehicle_id integer
---@param is_show_on_map boolean
---@return boolean is_success
function server.setVehicleShowOnMap(vehicle_id, is_show_on_map) end
---Fills a tank.
---@param vehicle_id integer
---@param tank_name string
---@param amount number
---@param FLUID_TYPE FLUID_TYPE
function server.setVehicleTank(vehicle_id, tank_name, amount, FLUID_TYPE) end
---Text shown when somebody looks at the vehicle.
---@param vehicle_id integer
---@param text string
---@return boolean is_success
function server.setVehicleTooltip(vehicle_id, text) end
---Switches the transponder.
---@param vehicle_id integer
---@param is_active boolean
---@return boolean is_success
function server.setVehicleTransponder(vehicle_id, is_active) end
---Fills up the ammo.
---@param vehicle_id integer
---@param name string
---@param amount number
function server.setVehicleWeapon(vehicle_id, name, amount) end
---Fog, rain and wind, 0 to 1.
---@param fog number
---@param rain number
---@param wind number
function server.setWeather(fog, rain, wind) end
---Spawns one object of an addon.
---@param transform_matrix SWMatrix
---@param addon_index integer
---@param location_index integer
---@param component_index integer
---@param parent_vehicle_id integer?
---@return SWSpawned data
---@return boolean is_success
function server.spawnAddonComponent(transform_matrix, addon_index, location_index, component_index, parent_vehicle_id) end
---Spawns a location of an addon.
---@param transform_matrix SWMatrix
---@param addon_index integer
---@param location_index integer
---@return SWMatrix out_transform_matrix
---@return boolean is_success
function server.spawnAddonLocation(transform_matrix, addon_index, location_index) end
---Spawns a vehicle of an addon.
---@param transform_matrix SWMatrix
---@param addon_index integer
---@param component_id integer
---@return integer vehicle_id
---@return boolean is_success
---@return integer[] group_vehicles
---@return integer group_id
function server.spawnAddonVehicle(transform_matrix, addon_index, component_id) end
---Spawns a sea animal.
---@param transform_matrix SWMatrix
---@param ANIMAL_TYPE ANIMAL_TYPE
---@param size_multiplier number
---@return integer object_id
---@return boolean is_success
function server.spawnAnimal(transform_matrix, ANIMAL_TYPE, size_multiplier) end
---Spawns a person.
---@param transform_matrix SWMatrix
---@param OUTFIT_TYPE OUTFIT_TYPE?
---@return integer object_id
---@return boolean is_success
function server.spawnCharacter(transform_matrix, OUTFIT_TYPE) end
---Spawns a land animal.
---@param transform_matrix SWMatrix
---@param CREATURE_TYPE CREATURE_TYPE
---@param size_multiplier number
---@return integer object_id
---@return boolean is_success
function server.spawnCreature(transform_matrix, CREATURE_TYPE, size_multiplier) end
---Spawns something to carry.
---@param transform_matrix SWMatrix
---@param EQUIPMENT_TYPE EQUIPMENT_TYPE
---@param int number
---@param float number
---@return integer object_id
---@return boolean is_success
function server.spawnEquipment(transform_matrix, EQUIPMENT_TYPE, int, float) end
---Makes an explosion.
---@param transform_matrix SWMatrix
---@param magnitude number
function server.spawnExplosion(transform_matrix, magnitude) end
---Makes a fire.
---@param transform_matrix SWMatrix
---@param fire_size number
---@param fire_magnitude number
---@param is_lit boolean
---@param is_explosive boolean
---@param parent_vehicle_id integer
---@param explosion_magnitude number
---@return integer object_id
---@return boolean is_success
function server.spawnFire(transform_matrix, fire_size, fire_magnitude, is_lit, is_explosive, parent_vehicle_id, explosion_magnitude) end
---A meteor falls.
---@param transform_matrix SWMatrix
---@param magnitude number
---@param is_spawn_tsunami boolean
---@return boolean is_success
function server.spawnMeteor(transform_matrix, magnitude, is_spawn_tsunami) end
---Many meteors fall.
---@param transform_matrix SWMatrix
---@param magnitude number
---@param is_spawn_tsunami boolean
---@return boolean is_success
function server.spawnMeteorShower(transform_matrix, magnitude, is_spawn_tsunami) end
---The game has this function, but its help does not describe it.
---@param ... any
---@return any
function server.spawnMissionComponent(...) end
---The game has this function, but its help does not describe it.
---@param ... any
---@return any
function server.spawnMissionLocation(...) end
---Spawns a location of this addon by its name.
---@param name string
---@param transform_matrix SWMatrix?
---@return boolean is_success
function server.spawnNamedAddonLocation(name, transform_matrix) end
---Spawns an object.
---@param transform_matrix SWMatrix
---@param OBJECT_TYPE OBJECT_TYPE
---@return integer object_id
---@return boolean is_success
function server.spawnObject(transform_matrix, OBJECT_TYPE) end
---The game has this function, but its help does not describe it.
---@param ... any
---@return any
function server.spawnThisAddonLocation(...) end
---The game has this function, but its help does not describe it.
---@param ... any
---@return any
function server.spawnThisPlaylistMissionLocation(...) end
---Makes a tornado.
---@param transform_matrix SWMatrix
---@return boolean is_success
function server.spawnTornado(transform_matrix) end
---Makes a tsunami.
---@param transform_matrix SWMatrix
---@param magnitude number
---@return boolean is_success
function server.spawnTsunami(transform_matrix, magnitude) end
---Spawns a saved vehicle by its file name.
---@param transform_matrix SWMatrix
---@param save_name string
---@return integer vehicle_id
---@return boolean is_success
---@return integer[] group_vehicles
---@return integer group_id
function server.spawnVehicle(transform_matrix, save_name) end
---Ties a rope, hose or cable between two rope hooks.
---@param vehicle_id_1 integer
---@param voxel_x_1 integer
---@param voxel_y_1 integer
---@param voxel_z_1 integer
---@param vehicle_id_2 integer
---@param voxel_x_2 integer
---@param voxel_y_2 integer
---@param voxel_z_2 integer
---@param length number
---@param ROPE_TYPE ROPE_TYPE
function server.spawnVehicleRope(vehicle_id_1, voxel_x_1, voxel_y_1, voxel_z_1, vehicle_id_2, voxel_x_2, voxel_y_2, voxel_z_2, length, ROPE_TYPE) end
---The game has this function, but its help does not describe it.
---@param ... any
---@return any
function server.spawnVehicleSavefile(...) end
---Spawns a volcano.
---@param transform_matrix SWMatrix
---@return boolean is_success
function server.spawnVolcano(transform_matrix) end
---Makes a whirlpool.
---@param transform_matrix SWMatrix
---@param magnitude number
---@return boolean is_success
function server.spawnWhirlpool(transform_matrix, magnitude) end
---@event
---Runs every tick, 60 times a second.
---@param game_ticks number
function onTick(game_ticks) end
---@event
---Runs when the world starts or scripts are reloaded. is_world_create is true only the first time.
---@param is_world_create boolean
function onCreate(is_world_create) end
---@event
---Runs when the world closes.
function onDestroy() end
---@event
---A chat message that begins with "?".
---@param full_message string
---@param user_peer_id integer
---@param is_admin boolean
---@param is_auth boolean
---@param command number
---@param ... any
function onCustomCommand(full_message, user_peer_id, is_admin, is_auth, command, ...) end
---@event
---A chat message.
---@param peer_id integer
---@param sender_name string
---@param message string
function onChatMessage(peer_id, sender_name, message) end
---@event
---Somebody joins.
---@param steam_id integer
---@param name string
---@param peer_id integer
---@param is_admin boolean
---@param is_auth boolean
function onPlayerJoin(steam_id, name, peer_id, is_admin, is_auth) end
---@event
---A player sits down.
---@param peer_id integer
---@param vehicle_id integer
---@param seat_name string
function onPlayerSit(peer_id, vehicle_id, seat_name) end
---@event
---A player gets up.
---@param peer_id integer
---@param vehicle_id integer
---@param seat_name string
function onPlayerUnsit(peer_id, vehicle_id, seat_name) end
---@event
---A character sits down.
---@param object_id integer
---@param vehicle_id integer
---@param seat_name string
function onCharacterSit(object_id, vehicle_id, seat_name) end
---@event
---A character gets up.
---@param object_id integer
---@param vehicle_id integer
---@param seat_name string
function onCharacterUnsit(object_id, vehicle_id, seat_name) end
---@event
---Somebody picks up a character.
---@param object_id_actor number
---@param object_id_target number
function onCharacterPickup(object_id_actor, object_id_target) end
---@event
---An animal is put into a seat.
---@param object_id integer
---@param vehicle_id integer
---@param seat_name string
function onCreatureSit(object_id, vehicle_id, seat_name) end
---@event
---An animal leaves a seat.
---@param object_id integer
---@param vehicle_id integer
---@param seat_name string
function onCreatureUnsit(object_id, vehicle_id, seat_name) end
---@event
---Somebody picks up an animal.
---@param object_id_actor number
---@param object_id_target number
---@param CREATURE_TYPE CREATURE_TYPE
)LUA"
R"LUA(function onCreaturePickup(object_id_actor, object_id_target, CREATURE_TYPE) end
---@event
---Somebody takes something.
---@param object_id_actor number
---@param object_id_target number
---@param EQUIPMENT_TYPE EQUIPMENT_TYPE
function onEquipmentPickup(object_id_actor, object_id_target, EQUIPMENT_TYPE) end
---@event
---Somebody drops something.
---@param object_id_actor number
---@param object_id_target number
---@param EQUIPMENT_TYPE EQUIPMENT_TYPE
function onEquipmentDrop(object_id_actor, object_id_target, EQUIPMENT_TYPE) end
---@event
---A player respawns.
---@param peer_id integer
function onPlayerRespawn(peer_id) end
---@event
---Somebody leaves.
---@param steam_id integer
---@param name string
---@param peer_id integer
---@param is_admin boolean
---@param is_auth boolean
function onPlayerLeave(steam_id, name, peer_id, is_admin, is_auth) end
---@event
---A player opens or closes the map.
---@param peer_id integer
---@param is_open boolean
function onToggleMap(peer_id, is_open) end
---@event
---A player dies.
---@param steam_id integer
---@param name string
---@param peer_id integer
---@param is_admin boolean
---@param is_auth boolean
function onPlayerDie(steam_id, name, peer_id, is_admin, is_auth) end
---@event
---A group of vehicles spawns. After onVehicleSpawn of each of them.
---@param group_id integer
---@param peer_id integer
---@param x number
---@param y number
---@param z number
---@param group_cost number
function onGroupSpawn(group_id, peer_id, x, y, z, group_cost) end
---@event
---A vehicle spawns. peer_id is -1 if a script did it.
---@param vehicle_id integer
---@param peer_id integer
---@param x number
---@param y number
---@param z number
---@param group_cost number
---@param group_id integer
function onVehicleSpawn(vehicle_id, peer_id, x, y, z, group_cost, group_id) end
---@event
---A vehicle is removed.
---@param vehicle_id integer
---@param peer_id integer
function onVehicleDespawn(vehicle_id, peer_id) end
---@event
---A vehicle is loaded, because a player is near. From now on its buttons, dials and seats work.
---@param vehicle_id integer
function onVehicleLoad(vehicle_id) end
---@event
---A vehicle is unloaded, because nobody is near.
---@param vehicle_id integer
function onVehicleUnload(vehicle_id) end
---@event
---A vehicle is moved by a player.
---@param vehicle_id integer
---@param peer_id integer
---@param x number
---@param y number
---@param z number
function onVehicleTeleport(vehicle_id, peer_id, x, y, z) end
---@event
---A character or object is loaded, because a player is near.
---@param object_id integer
function onObjectLoad(object_id) end
---@event
---A character or object is unloaded.
---@param object_id integer
function onObjectUnload(object_id) end
---@event
---Somebody presses a button on a vehicle.
---@param vehicle_id integer
---@param peer_id integer
---@param button_name string
---@param is_pressed boolean
function onButtonPress(vehicle_id, peer_id, button_name, is_pressed) end
---@event
---An object of an addon is spawned.
---@param id number
---@param component_name string
---@param TYPE_STRING number
---@param addon_index integer
function onSpawnAddonComponent(id, component_name, TYPE_STRING, addon_index) end
---@event
---A vehicle is damaged.
---@param vehicle_id integer
---@param damage_amount number
---@param voxel_x integer
---@param voxel_y integer
---@param voxel_z integer
---@param body_index integer
function onVehicleDamaged(vehicle_id, damage_amount, voxel_x, voxel_y, voxel_z, body_index) end
---@event
---A fire goes out.
---@param fire_x number
---@param fire_y number
---@param fire_z number
function onFireExtinguished(fire_x, fire_y, fire_z) end
---@event
---A forest fire starts.
---@param fire_objective_id integer
---@param fire_x number
---@param fire_y number
---@param fire_z number
function onForestFireSpawned(fire_objective_id, fire_x, fire_y, fire_z) end
---@event
---A forest fire is out.
---@param fire_objective_id integer
---@param fire_x number
---@param fire_y number
---@param fire_z number
function onForestFireExtinguished(fire_objective_id, fire_x, fire_y, fire_z) end
---@event
---A tornado appears.
---@param transform SWMatrix
function onTornado(transform) end
---@event
---A meteor falls.
---@param transform SWMatrix
---@param magnitude number
function onMeteor(transform, magnitude) end
---@event
---A tsunami starts.
---@param transform SWMatrix
---@param magnitude number
function onTsunami(transform, magnitude) end
---@event
---A whirlpool appears.
---@param transform SWMatrix
---@param magnitude number
function onWhirlpool(transform, magnitude) end
---@event
---A volcano erupts.
---@param transform SWMatrix
function onVolcano(transform) end
---@event
---Oil gets into the sea.
---@param tile_x number
---@param tile_y number
---@param delta number
---@param total number
---@param vehicle_id integer
function onOilSpill(tile_x, tile_y, delta, total, vehicle_id) end
---@event
---All oil is gone.
function onClearOilSpill() end
---@event
---An answer to server.httpGet.
---@param port integer
---@param request string
---@param reply string
function httpReply(port, request, reply) end
)LUA"
;
}  // namespace ls
