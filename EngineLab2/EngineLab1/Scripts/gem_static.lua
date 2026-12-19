---@class StaticGemBehaviour: Behaviour
local Gem = Behaviour.extend()
function Gem:init()
    assert(self:is_alive(), "Static gem has no native owner")
end
return Gem
