#include "cli/app.hpp"

#include "cli/args.hpp"
#include "cli/menu.hpp"
#include "cli/runner.hpp"
#include "urban/core/memory_limit.hpp"
#include "urban/core/platform.hpp"
#include "urban/core/registry.hpp"
#include "urban/modules/all.hpp"

namespace urban::cli {

namespace {

bool needs_memory_limit(CommandKind kind) {
    return kind == CommandKind::Run || kind == CommandKind::Validate ||
           kind == CommandKind::Interactive;
}

}  // namespace

int run_app(const std::vector<std::string>& args, std::istream& in, std::ostream& out,
            std::ostream& err, bool apply_process_limits) {
    auto command = parse_args(args);
    if (!command) {
        print_error(command.error(), err);
        return exit_code_for(command.error().code);
    }

    // Tope de memoria del proceso (ver include/urban/core/memory_limit.hpp).
    // Solo lo aplica el ejecutable real: las pruebas llaman run_app sin tocar
    // los límites del proceso de pruebas.
    if (apply_process_limits && needs_memory_limit(command->kind)) {
        const core::MemoryLimitRequest request{command->max_memory_mb,
                                               core::memory_limit_env_value()};
        auto plan =
            core::plan_memory_limit(request, core::physical_memory_mb(), core::sanitizers_enabled(),
                                    core::memory_limit_supported());
        if (!plan) {
            print_error(plan.error(), err);
            return exit_code_for(plan.error().code);
        }
        const core::MemoryLimit& applied = core::apply_memory_limit(*plan);
        if (applied.source == core::MemoryLimitSource::Unavailable) {
            err << "aviso: se continúa " << core::describe(applied) << '\n';
        }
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
