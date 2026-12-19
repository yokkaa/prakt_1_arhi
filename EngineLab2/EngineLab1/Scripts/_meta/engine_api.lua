---@meta _
-- IDE declarations only. Never execute or require this file.
---@alias BehaviourFields table<string, number|boolean|string>
---@class Vec3
---@field x number
---@field y number
---@field z number
Vec3 = {}
---@overload fun(): Vec3
---@param x number
---@param y number
---@param z number
---@return Vec3
function Vec3.new(x, y, z) end

---@class Transform
---@field position Vec3
---@field rotation Vec3 Euler angles in degrees.
---@field scale Vec3
Transform = {}
---@return Transform
function Transform.new() end

---@class Entity
Entity = {}
---Handles become invalid after destruction or scene replacement.
---@return boolean
function Entity:valid() end

---Returns a copy; edits require a setter.
---@return BehaviourFields
function Entity:get_fields() end

---Returns a copy; edits require a setter.
---@return Transform
function Entity:get_transform() end

---Returns a copy; edits require a setter.
---@return Vec3
function Entity:get_position() end

---@return Vec3
function Entity:get_velocity() end

---@return string
function Entity:get_tag() end

---@return boolean
function Entity:has_rigidbody() end

---@return boolean
function Entity:has_collider() end

---@return boolean
function Entity:destroy() end

---@param value Transform
function Entity:set_transform(value) end

---@param value Vec3
function Entity:set_position(value) end

---@param value Vec3
function Entity:set_velocity(value) end

---@param value string
function Entity:set_tag(value) end

---@param mesh string
---@param material string
function Entity:set_mesh(mesh, material) end

---@class WorldAPI
WorldAPI = {}
---Loads Assets/Prefabs/<name>.json; applies components and behaviour fields.
---@param name string
---@param position Vec3
---@return Entity
function WorldAPI:spawn_prefab(name, position) end

---Returns template defaults as a copy.
---@param name string
---@return BehaviourFields
function WorldAPI:prefab_fields(name) end

---@param tag string
---@param position Vec3
---@return Entity
function WorldAPI:spawn(tag, position) end

---@param source Entity
---@param tag string
---@param position Vec3
---@return Entity
function WorldAPI:clone(source, tag, position) end

---@return Entity[]
function WorldAPI:entities() end

---May return an empty array; check the first element before use.
---@param tag string
---@return Entity[]
function WorldAPI:find_by_tag(tag) end

---Center-distance query, not a raycast or collider intersection.
---@param center Vec3
---@param radius number
---@return Entity[]
function WorldAPI:nearby(center, radius) end

---Up to 8 lines, 100 bytes each.
---@param lines string[]
function WorldAPI:set_hud(lines) end

---@param name string
---@return boolean
function WorldAPI:action_down(name) end

---@param name string
---@return boolean
function WorldAPI:action_pressed(name) end

---@param name string
---@return boolean
function WorldAPI:action_released(name) end

---@type WorldAPI
engine = nil
---@param message string
function engine_log(message) end

---@class Behaviour
---@field owner Entity
Behaviour = {}
---@return Behaviour
function Behaviour.extend() end
---Called after the scene has been attached.
function Behaviour:init() end
---@param dt number Seconds, nonnegative.
function Behaviour:update(dt) end
---Called before world API revocation; clean up spawned objects here.
function Behaviour:shutdown() end

---@class GameRules
---@field ROUND_SECONDS number
---@field REQUIRED_PICKUPS integer
---@field PICKUP_RADIUS number
---@field REQUIRE_INTERACT boolean
---@field TITLE string

---@class GameRules
---@field GEM_COUNT integer
---@field OBSTACLE_COUNT integer
---@field OBSTACLES_ENABLED boolean
---@field RANDOM_SEED integer

---Inherited native C++ method; returns the entity owning this behaviour.
---@return Entity
function Behaviour:get_owner() end
---@return boolean
function Behaviour:is_alive() end

---Accepts the native C++ base; true while its owning entity exists.
---@param behaviour Behaviour
---@return boolean
function is_native_behaviour(behaviour) end
