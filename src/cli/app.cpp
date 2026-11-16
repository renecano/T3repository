#include "cli/app.hpp"

#include "cli/args.hpp"
#include "cli/menu.hpp"
#include "cli/runner.hpp"
#include "urban/core/platform.hpp"
#include "urban/core/registry.hpp"
#include "urban/modules/all.hpp"

namespace urban::cli {

int run_app(const std::vector<std::string>& args, std::istream& in, std::ostream& out,
            std::ostream& err) {
    auto command = parse_args(args);
    if (!command) {
        print_error(command.error(), err);
        return exit_code_for(command.error().code);
    }

    core::Registry registry;
    if (core::Status st = modules::register_all_modules(registry); !st) {
        // Un registro inválido es un bug de un módulo: se reporta como error interno.
        core::Error error = st.error();
        error.code = core::ErrorCode::Internal;
        error.message = "registro de módulos inválido: " + error.message;
        print_error(error, err);
        return kExitInternal;
    }

    switch (command->kind) {
        case CommandKind::Help: out << usage(); return kExitOk;
        case CommandKind::Version: {
            const core::BuildInfo& info = core::build_info();
            out << "urban_os " << info.version << " (" << info.build_type << ", " << info.compiler
                << ", " << info.platform << ")\n";
            return kExitOk;
        }
        case CommandKind::List: return command_list(registry, command->module, out, err);
        case CommandKind::Validate: return command_validate(command->run, out, err);
        case CommandKind::Run: return command_run(registry, command->run, out, err);
        case CommandKind::Interactive: return run_interactive(registry, in, out, err);
    }
    return kExitInternal;
}

}  // namespace urban::cli
