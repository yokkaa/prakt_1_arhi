-- Complete gameplay rules: edit this file next to the EXE, ESC -> F6 -> ENTER.
-- C++ supplies entities, input, world queries, drawing and physics only.
-- All layout decisions live in Lua. Connected grid corridors guarantee access.
local GRID, STEP = 9, 1.35
local PLAYER_START = {0, 0.55, 5.4}
local START_CELL = 77 -- row 9, column 5

local function integer(value, lo, hi, name)
    assert(type(value) == "number" and value % 1 == 0 and value >= lo and value <= hi,
        name .. " must be an integer in " .. lo .. ".." .. hi)
end

local function cell_position(id)
    return ((id - 1) % GRID - 4) * STEP, (math.floor((id - 1) / GRID) - 4) * STEP
end

local function connected(blocked)
    local queue, seen = {START_CELL}, {[START_CELL] = true}
    local head = 1
    while head <= #queue do
        local id = queue[head]
        head = head + 1
        local col, row = (id - 1) % GRID, math.floor((id - 1) / GRID)
        local neighbours = {}
        if col > 0 then neighbours[#neighbours + 1] = id - 1 end
        if col < GRID - 1 then neighbours[#neighbours + 1] = id + 1 end
        if row > 0 then neighbours[#neighbours + 1] = id - GRID end
        if row < GRID - 1 then neighbours[#neighbours + 1] = id + GRID end
        for _, n in ipairs(neighbours) do
            if not blocked[n] and not seen[n] then
                seen[n] = true
                queue[#queue + 1] = n
            end
        end
    end
    for id = 1, GRID * GRID do
        if not blocked[id] and not seen[id] then return false end
    end
    return true
end

local function layout(seed, obstacle_count, gem_count)
    -- Local PRNG: fixed seed reproduces a layout without changing Lua's global RNG.
    local state = seed
    local function random(n)
        state = (state * 48271) % 2147483647
        return state % n + 1
    end
    local function shuffle(list)
        for i = #list, 2, -1 do
            local j = random(i)
            list[i], list[j] = list[j], list[i]
        end
    end
    local candidates, blocked, walls = {}, {}, {}
    for id = 1, GRID * GRID do
        local x, z = cell_position(id)
        -- Keep the player's starting area clear.
        if math.abs(x) > STEP or math.abs(z - PLAYER_START[3]) > STEP then
            candidates[#candidates + 1] = id
        end
    end
    shuffle(candidates)
    for _, id in ipairs(candidates) do
        if #walls == obstacle_count then break end
        blocked[id] = true
        if connected(blocked) then walls[#walls + 1] = id else blocked[id] = nil end
    end
    assert(#walls == obstacle_count, "Cannot fit obstacles; reduce OBSTACLE_COUNT")
    local free = {}
    for id = 1, GRID * GRID do
        if id ~= START_CELL and not blocked[id] then free[#free + 1] = id end
    end
    shuffle(free)
    assert(#free >= gem_count, "Not enough free cells for gems")
    local gems = {}
    for i = 1, gem_count do
        local x, z = cell_position(free[i])
        -- Small jitter preserves the corridor clearance of the grid.
        gems[i] = {x + (random(201) - 101) / 1000, 0.8,
                   z + (random(201) - 101) / 1000}
    end
    return walls, gems
end

---@class GemGame: Behaviour, GameRules
---@field owner Entity
---@field player Entity
---@field items table<string, GemItem>
---@field score integer
---@field remaining number
---@field elapsed number
---@field phase string
---@field message string
---@field obstacles Entity[]
---@field seed integer
local Game = Behaviour.extend()

---@class GemItem
---@field entity Entity
---@field x number
---@field y number
---@field z number
---@field index integer

function Game:init()
    assert(self:is_alive(), "Native behaviour owner is missing")
    integer(self.GEM_COUNT, 1, 40, "GEM_COUNT")
    integer(self.OBSTACLE_COUNT, 0, 30, "OBSTACLE_COUNT")
    integer(self.RANDOM_SEED, 0, 2147483646, "RANDOM_SEED")
    assert(type(self.OBSTACLES_ENABLED) == "boolean", "OBSTACLES_ENABLED must be boolean")
    assert(self.ROUND_SECONDS > 0, "ROUND_SECONDS must be positive")
    assert(self.REQUIRED_PICKUPS >= 1 and self.REQUIRED_PICKUPS <= self.GEM_COUNT
        and self.REQUIRED_PICKUPS % 1 == 0, "REQUIRED_PICKUPS must be 1..GEM_COUNT")
    assert(self.PICKUP_RADIUS > 0, "PICKUP_RADIUS must be positive")
    self.items = {}
    self.player = engine:find_by_tag("Player Cube")[1]
    assert(self.player and self.player:valid(), "Player Cube is missing")
    self:restart()
end

function Game:clear_items()
    for _, item in pairs(self.items or {}) do item.entity:destroy() end
    self.items = {}
    for _, entity in ipairs(self.obstacles or {}) do entity:destroy() end
    self.obstacles = {}
end

function Game:restart()
    self:clear_items()
    self.score, self.remaining, self.elapsed = 0, self.ROUND_SECONDS, 0
    self.phase, self.message = "playing", "Collect the gold gems!"
    self.player:set_position(Vec3.new(PLAYER_START[1], PLAYER_START[2], PLAYER_START[3]))
    if self.player:has_rigidbody() then self.player:set_velocity(Vec3.new()) end
    self.seed = self.RANDOM_SEED ~= 0 and self.RANDOM_SEED or math.random(1, 2147483646)
    local walls, spawns = layout(self.seed,
        self.OBSTACLES_ENABLED and self.OBSTACLE_COUNT or 0, self.GEM_COUNT)
    for index, id in ipairs(walls) do
        local x, z = cell_position(id)
        local entity = engine:spawn_prefab("obstacle", Vec3.new(x, 1.2, z))
        self.obstacles[#self.obstacles + 1] = entity
        entity:set_tag("RoundObstacle_" .. index)
    end
    for index, p in ipairs(spawns) do
        local tag = "RoundGem_" .. index
        local entity = engine:spawn_prefab("gem", Vec3.new(p[1], p[2], p[3]))
        entity:set_tag(tag)
        -- Track immediately, so shutdown can clean up even if setup fails later.
        self.items[tag] = {entity = entity, x = p[1], y = p[2], z = p[3], index = index}

    end
    self:publish_hud()
end

-- These are game events handled entirely in Lua. Pickup is derived from a world query.
function Game:on_pickup(tag)
    local item = self.items[tag]
    if self.phase ~= "playing" or not item or not item.entity:valid() then return end
    item.entity:destroy()
    self.items[tag] = nil
    self.score = self.score + 1
    self.message = "Gem collected!"
    if self.score >= self.REQUIRED_PICKUPS then
        self.phase, self.message = "won", "VICTORY! Goal reached."
    end
end

function Game:on_timeout()
    self.phase, self.message = "lost", "TIME IS UP! Try again."
end

function Game:publish_hud()
    engine:set_hud({
        self.TITLE,
        string.format("Gems: %d / %d     Time: %.1f s", self.score, self.REQUIRED_PICKUPS, self.remaining),
        string.format("Radius: %.1f     Pickup: %s", self.PICKUP_RADIUS,
            self.REQUIRE_INTERACT and "press F" or "automatic"),
        string.format("Field: %d gems | %d obstacles | Seed: %d", self.GEM_COUNT, #self.obstacles, self.seed),
        self.message,
        "WASD - move | Space - jump | R - restart round",
        "ESC - menu | edit bootstrap.lua | F6 / ENTER - reload",
    })
end

function Game:update(dt)
    if engine:action_pressed("RestartRound") then
        if self.player and self.player:valid() then self:restart() end
        return
    end
    if self.phase ~= "playing" then return end
    if not self.player:valid() then
        self.phase, self.message = "lost", "Player is missing. ESC to reload the scene."
        self:publish_hud()
        return
    end
    self.remaining = math.max(0, self.remaining - dt)
    self.elapsed = self.elapsed + dt
    -- Explicit rule: time expiry wins over a pickup in the same tick.
    if self.remaining <= 0 then
        self:on_timeout()
        self:publish_hud()
        return
    end
    local position = self.player:get_position()
    if position.y < -4 then
        self.phase, self.message = "lost", "You fell off the arena! Press R."
        self:publish_hud()
        return
    end
    if not self.REQUIRE_INTERACT or engine:action_pressed("Interact") then
        -- Snapshot query: deleting an item does not invalidate the iteration.
        for _, entity in ipairs(engine:nearby(position, self.PICKUP_RADIUS)) do
            if entity:valid() then self:on_pickup(entity:get_tag()) end
            if self.phase ~= "playing" then break end
        end
    end
    self:publish_hud()
end

function Game:shutdown()
    self:clear_items()
    engine:set_hud({})
end

return Game
