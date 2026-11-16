#include "urban/modules/all.hpp"

#include "urban/modules/infrastructure.hpp"
#include "urban/modules/logistics.hpp"
#include "urban/modules/routing.hpp"
#include "urban/modules/sectorization.hpp"

namespace urban::modules {

core::Status register_all_modules(core::Registry& registry) {
    using Register = core::Status (*)(core::Registry&);
    constexpr Register kModules[] = {&register_routing, &register_infrastructure,
                                     &register_logistics, &register_sectorization};
    for (const Register register_module : kModules) {
        if (core::Status status = register_module(registry); !status) {
            return status;
        }
    }
    return core::Status::success();
}

}  // namespace urban::modules
