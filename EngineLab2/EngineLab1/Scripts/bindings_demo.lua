-- Binding demonstration. The final mechanic will be specified in section 2.4.
-- Live demo: ESC -> edit these values in the deployed file -> F6 -> ENTER -> T.
local SPAWN_OFFSET = 2
local LAUNCH_SPEED = 3
---@class BindingsDemo: Behaviour
---@field player Entity
---@field spawned Entity[]
local Demo = Behaviour.extend()

function Demo:init()
    self.player = engine:find_by_tag("Player Cube")[1]
    self.spawned = {}
    engine_log("Bindings ready: T clones the player, Y removes spawned copies")
end

function Demo:update(dt)
    if not self.player or not self.player:valid() then return end
    if engine:action_pressed("ScriptSpawn") then
        local p = self.player:get_position()
        p.x = p.x + SPAWN_OFFSET
        local copy = engine:clone(self.player, "Script Copy", p)
        if copy:has_rigidbody() then copy:set_velocity(Vec3.new(0, LAUNCH_SPEED, 0)) end
        table.insert(self.spawned, copy)
        engine_log("Entities near player: " .. #engine:nearby(p, 5))
    end
    if engine:action_pressed("ScriptDestroy") then
        for _, entity in ipairs(self.spawned) do entity:destroy() end
        self.spawned = {}
    end
end

function Demo:shutdown()
    for _, entity in ipairs(self.spawned or {}) do entity:destroy() end
    self.spawned = {}
end

return Demo
