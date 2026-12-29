#include <clapp/clapp.hpp>
#include <xiao/version.hpp>

import std;
import taihu.support;
import taihu.lex;
import taihu.pp;
import taihu.ast;
import taihu.parse;
import taihu.codegen;
import taihu.driver;

using namespace taihu::support;
using taihu::codegen::OptLevel;
using taihu::driver::run;
using taihu::driver::Step;
using taihu::lex::Standard;

template <>
inline constexpr std::array clapp::choices< Standard > {
    Choice {"c11", Standard::c11},
    Choice {"c23", Standard::c23},
};

template <>
inline constexpr std::array clapp::choices< OptLevel > {
    Choice {"0", OptLevel::O0},
    Choice {"1", OptLevel::O1},
};

namespace
{
    struct Options
    {
        bool                       dump_tokens {};
        bool                       dump_ast {};
        bool                       dump_ir {};
        bool                       verbose {};
        bool                       preprocess_only {};
        bool                       no_line_markers {};
        Standard                   standard { Standard::c23 };
        OptLevel                   opt_level { OptLevel::O0 };
        bool                       compile_only {};
        std::string                output;
        std::vector< std::string > defines;
        std::vector< std::string > include_dirs;
        std::vector< std::string > inputs;
    };

    std::string predefines( const std::vector< std::string >& defines )
    {
        std::string text;
        for ( const std::string_view define : defines )
        {
            if ( const auto equals = define.find( '=' ); equals == std::string_view::npos )
                std::format_to( std::back_inserter( text ), "#define {} 1\n", define );
            else
                std::format_to( std::back_inserter( text ), "#define {} {}\n", define.substr( 0, equals ), define.substr( equals + 1 ) );
        }
        return text;
    }

    void dump_token( const SourceManager& sources, const taihu::pp::Preprocessor& preprocessor, const taihu::lex::Token& token )
    {
        using taihu::lex::TokenFlags;

        const auto [ line, column ] = sources.line_column( sources.file_location( token.location ) );

        std::string line_out = std::format( "{} '{}' {}:{}", token.kind, preprocessor.spelling( token ), line, column );
        if ( token.has( TokenFlags::at_line_start ) ) line_out += " [bol]";
        if ( token.has( TokenFlags::leading_space ) ) line_out += " [space]";
        if ( token.has( TokenFlags::needs_cleaning ) ) line_out += " [clean]";
        if ( token.has( TokenFlags::no_expand ) ) line_out += " [painted]";
        if ( sources.is_expansion( token.location ) ) line_out += " [macro]";
        if ( token.encoding != taihu::lex::Encoding::none ) std::format_to( std::back_inserter( line_out ), " [{}]", token.encoding );
        std::println( "{}", line_out );
    }

    void set_up( taihu::pp::Preprocessor& preprocessor, const std::optional< FileId > defines, const Options& options )
    {
        for ( const auto& dir : options.include_dirs ) preprocessor.add_include_dir( dir );
        if ( defines ) preprocessor.push_file( *defines );
    }

    void compile( const SourceManager& sources, DiagnosticEngine& diags, Interner& interner, taihu::pp::Preprocessor& preprocessor,
                  const std::filesystem::path& object, std::optional< taihu::codegen::Jit >& jit, const Options& options,
                  std::vector< Step >& steps )
    {
        taihu::ast::ASTCtx                      ctx { sources };
        std::vector< taihu::ast::FunctionDecl > functions;

        const bool parsed = run( steps, "parse",
                                 [ & ]( Step& )
                                 {
                                     const auto           before = diags.error_count();
                                     taihu::parse::Parser parser { preprocessor, ctx, diags, interner };
                                     functions = parser.parse();
                                     return diags.error_count() == before;
                                 } );
        if ( !parsed ) return;

        if ( options.dump_ast ) std::print( "{}", taihu::ast::dump( functions, sources, Painter { color_enabled( stdout ) } ) );
        if ( options.dump_ir ) std::print( "{}", taihu::codegen::dump_ir( ctx, functions, options.opt_level ) );
        if ( options.dump_ast || options.dump_ir ) return;

        run( steps, "codegen",
             [ & ]( Step& )
             {
                 const auto written
                     = jit ? jit->add( ctx, functions ) : taihu::codegen::write_object( ctx, functions, object, options.opt_level );
                 if ( !written ) diags.report( DiagnosticId::codegen_failed, written.error() );
                 return written.has_value();
             } );
    }

    void preprocess( SourceManager& sources, DiagnosticEngine& diags, Interner& interner, const FileId file,
                     const std::optional< FileId > defines, const Options& options )
    {
        taihu::pp::Preprocessor preprocessor { sources, diags, interner, file, { options.standard } };
        set_up( preprocessor, defines, options );

        taihu::pp::Printer printer {
            sources,
            preprocessor,
            { .line_markers = !options.no_line_markers, .color = color_enabled( stdout ) }
        };

        for ( auto token = preprocessor.next(); !token.is( taihu::lex::TokenKind::eof ); token = preprocessor.next() )
        {
            if ( options.dump_tokens ) dump_token( sources, preprocessor, token );
            if ( options.preprocess_only ) printer.add( token );
        }

        if ( options.preprocess_only ) std::print( "{}", printer.finish() );
    }

    clapp::Command< Options > shared_args( clapp::Command< Options > command )
    {
        return command.arg( &Options::verbose, "--verbose", "print commands before running them, then a summary of every step" )
            .arg( &Options::standard, "--std <standard>", "the C standard to follow, also written -std=<standard>" )
            .arg( &Options::opt_level, "-O <level>", "how much to optimise, written -O0 or -O1" )
            .arg( &Options::defines, "-D <name[=value]>", "define a macro" )
            .arg( &Options::include_dirs, "-I <dir>", "search this folder for header files" )
            .arg( &Options::inputs, "<files>", "C source files", clapp::required );
    }
} // namespace

std::int32_t main( const int argc, const char* const * argv )
{
    use_utf8_console();

    const clapp::Theme theme { .heading = clapp::orange | clapp::bold, .name = clapp::grey, .value = clapp::peach };

    const auto run_command
        = clapp::Command< Options > { "taihu run", "compile a program in memory and run it" }.theme( theme ).with( shared_args );

    const auto command = clapp::Command< Options > { "taihu", "a C23 compiler built on xiao, use `taihu run <files>` to run a program" }
                             .version( std::format( "taihu {} (xiao {})", TAIHU_VERSION, xiao::version ) )
                             .theme( theme )
                             .arg( &Options::dump_tokens, "--dt", "print each file's tokens after preprocessing and stop" )
                             .arg( &Options::dump_ast, "--dump-ast", "print each file's syntax tree and stop" )
                             .arg( &Options::dump_ir, "--dump-ir", "print each file's xiao IR and stop" )
                             .arg( &Options::preprocess_only, "-E", "print each file after preprocessing and stop" )
                             .arg( &Options::no_line_markers, "-P", "leave line markers out of the -E output" )
                             .arg( &Options::compile_only, "-c", "write an object file for each file and don't link" )
                             .arg( &Options::output, "-o <file>", "where to write the result" )
                             .with( shared_args )
                             .check(
                                 []( const Options& options ) -> std::expected< void, std::string >
                                 {
                                     if ( options.compile_only && !options.output.empty() && options.inputs.size() > 1 )
                                         return std::unexpected( "-c with -o takes one file" );
                                     return {};
                                 } );

    std::vector< std::string > args { argv, argv + argc };
    for ( auto& arg : args )
    {
        if ( arg == "--" ) break;
        if ( arg == "-std" || arg.starts_with( "-std=" ) ) arg.insert( 0, "-" );
    }
    const bool run_program = args.size() > 1 && args[ 1 ] == "run";
    if ( run_program ) args.erase( args.begin() + 1 );
    const auto pointers = args | std::views::transform( &std::string::c_str ) | std::ranges::to< std::vector >();

    const auto parsed = ( run_program ? run_command : command ).parse( static_cast< int >( pointers.size() ), pointers.data() );
    if ( !parsed ) return parsed.error().show();
    const Options& options = *parsed;

    SourceManager            sources;
    DiagnosticEngine         diags { sources };
    Interner                 interner;
    const DiagnosticRenderer renderer { sources, theme_classic, color_enabled( stderr ) };

    std::optional< FileId > defines;
    if ( !options.defines.empty() ) defines = sources.add_file( "<cli>", predefines( options.defines ) );

    const taihu::driver::TempDir         temp;
    std::vector< std::filesystem::path > objects;
    std::vector< Step >                  steps;
    std::optional< taihu::codegen::Jit > jit;
    if ( run_program ) jit.emplace( options.opt_level );
    const bool only_preprocess = options.preprocess_only || options.dump_tokens;

    const auto process = [ & ]( const std::string& input, Step& step )
    {
        const auto before = diags.error_count();
        const auto file   = sources.load_file( input );
        if ( !file )
        {
            diags.report( DiagnosticId::cannot_open_file, input ).help( "check that the path is right and the file is readable" );
            return false;
        }

        if ( only_preprocess )
        {
            preprocess( sources, diags, interner, *file, defines, options );
            return diags.error_count() == before;
        }

        const auto name   = std::filesystem::path { input }.stem().string();
        auto       object = temp.path() / std::format( "{}-{}.obj", objects.size(), name );
        if ( options.compile_only ) object = options.output.empty() ? name + ".obj" : options.output;

        taihu::pp::Preprocessor preprocessor { sources, diags, interner, *file, { options.standard } };
        set_up( preprocessor, defines, options );
        compile( sources, diags, interner, preprocessor, object, jit, options, step.children );
        objects.push_back( std::move( object ) );
        return diags.error_count() == before;
    };

    for ( const auto& input : options.inputs )
        run( steps, std::format( "{} {}", only_preprocess ? "preprocess" : "compile", input ),
             [ & ]( Step& step )
             {
                 return process( input, step );
             } );

    if ( !only_preprocess && !options.dump_ast && !options.dump_ir && !options.compile_only )
    {
        const std::filesystem::path output = options.output.empty() ? "a.exe" : options.output;
        std::vector< Step >         root;
        run( root, jit ? "load program" : std::format( "link {}", output.generic_string() ),
             [ & ]( Step& step )
             {
                 step.children = std::move( steps );
                 if ( diags.error_count() > 0 ) return false;

                 if ( jit )
                 {
                     const auto loaded = jit->load();
                     if ( !loaded ) diags.report( DiagnosticId::codegen_failed, loaded.error() );
                     return loaded.has_value();
                 }

                 const auto linker = taihu::driver::find_linker();
                 if ( !linker )
                 {
                     diags.report( DiagnosticId::no_linker ).help( "install LLVM, or add its `bin` folder to `PATH`" );
                     return false;
                 }

                 if ( taihu::driver::link( *linker, objects, output, options.verbose ) ) return true;
                 diags.report( DiagnosticId::link_failed, output.generic_string() );
                 return false;
             } );
        steps = std::move( root );
    }

    if ( !diags.all().empty() ) std::print( stderr, "{}", renderer.render_all( diags ) );
    if ( options.verbose ) std::print( stderr, "{}", taihu::driver::Summary { Painter { color_enabled( stderr ) } }.render( steps ) );
    if ( diags.error_count() > 0 ) return 1;
    return jit ? jit->run() : 0;
}
