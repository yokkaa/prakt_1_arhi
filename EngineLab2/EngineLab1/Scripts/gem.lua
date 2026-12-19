---@class GemBehaviour: Behaviour
---@field ROTATION_SPEED number
---@field BOB_AMPLITUDE number
---@field BOB_FREQUENCY number
---@field elapsed number
---@field base_y number
local Gem = Behaviour.extend()
function Gem:init()
    assert(self:is_alive(), "Gem has no native owner")
    assert(self.BOB_AMPLITUDE >= 0 and self.BOB_AMPLITUDE <= 0.3, "BOB_AMPLITUDE must be 0..0.3")
    self.elapsed = 0
    self.base_y = self:get_owner():get_position().y
end
function Gem:update(dt)
    self.elapsed = self.elapsed + dt
    local transform = self.owner:get_transform()
    transform.rotation.y = self.elapsed * self.ROTATION_SPEED
    transform.position.y = self.base_y + self.BOB_AMPLITUDE * math.sin(self.elapsed * self.BOB_FREQUENCY)
    self.owner:set_transform(transform)
end
return Gem
