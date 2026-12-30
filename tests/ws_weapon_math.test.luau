local T = require("vise_test")
local Config = require("ws_config")
local I18n = require("ws_i18n")

T.test("weapon settings survive sanitize independently and are translated", function()
    for _, key in ipairs({"wheel", "catalog", "header", "mag"}) do
        local field = "weapon_" .. key
        T.equal(Config.defaults()[field], true)
        T.equal(Config.sanitize({[field] = false})[field], false)
        T.equal(Config.sanitize({[field] = "bad"})[field], true)
        local k = "menu_" .. field
        T.equal(I18n.t("en", k) ~= k and I18n.t("ru", k) ~= I18n.t("en", k), true)
    end
    local flags = Config.to_core_payload(Config.sanitize({weapon_header=false, weapon_mag=false}))
    T.equal(flags.weaponCatalog, true)
    T.equal(flags.weaponHeader, false)
    T.equal(flags.weaponMag, false)
end)
