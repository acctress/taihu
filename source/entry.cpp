#include <clapp/clapp.hpp>
#include <xiao/version.hpp>

import std;
import taihu.support;
import taihu.lex;
import taihu.pp;

using namespace taihu::support;
using taihu::lex::Standard;

template <>
inline constexpr std::array clapp::choices< Standard > {
    clapp::Choice< Standard > { "c11", Standard::c11 },
    clapp::Choice< Standard > { "c23", Standard::c23 },
};

namespace
{
    struct Options
    {
        bool                       dump_tokens {};
        bool                       preprocess_only {};
        bool                       no_line_markers {};
        Standard                   standard { Standard::c23 };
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

    void preprocess( SourceManager& sources, DiagnosticEngine& diags, Interner& interner, const FileId file,
                     const std::optional< FileId > defines, const Options& options )
    {
        taihu::pp::Preprocessor preprocessor { sources, diags, interner, file, { options.standard } };

        for ( const auto& dir : options.include_dirs ) preprocessor.add_include_dir( dir );
        if ( defines ) preprocessor.push_file( *defines );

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
} // namespace

std::int32_t main( const int argc, const char* const * argv )
{
    use_utf8_console();

    const auto command
        = clapp::Command< Options > { "taihu", "a C23 compiler built on xiao" }
              .version( std::format( "taihu {} (xiao {})", TAIHU_VERSION, xiao::version ) )
              .theme( { .heading = clapp::orange | clapp::bold, .name = clapp::grey, .value = clapp::peach } )
              .arg( &Options::dump_tokens, "--dt", "print each file's tokens after preprocessing and stop" )
              .arg( &Options::preprocess_only, "-E", "print each file after preprocessing and stop" )
              .arg( &Options::no_line_markers, "-P", "leave line markers out of the -E output" )
              .arg( &Options::standard, "--std <standard>", "the C standard to follow, also written -std=<standard>" )
              .arg( &Options::defines, "-D <name[=value]>", "define a macro" )
              .arg( &Options::include_dirs, "-I <dir>", "search this folder for header files" )
              .arg( &Options::inputs, "<files>", "C source files", clapp::required );

    std::vector< std::string > args { argv, argv + argc };
    for ( auto& arg : args )
    {
        if ( arg == "--" ) break;
        if ( arg == "-std" || arg.starts_with( "-std=" ) ) arg.insert( 0, "-" );
    }
    const auto pointers = args | std::views::transform( &std::string::c_str ) | std::ranges::to< std::vector >();

    const auto parsed = command.parse( argc, pointers.data() );
    if ( !parsed ) return parsed.error().show();
    const Options& options = *parsed;

    SourceManager            sources;
    DiagnosticEngine         diags { sources };
    Interner                 interner;
    const DiagnosticRenderer renderer { sources, theme_classic, color_enabled( stderr ) };

    std::optional< FileId > defines;
    if ( !options.defines.empty() ) defines = sources.add_file( "<cli>", predefines( options.defines ) );

    for ( const auto& input : options.inputs )
    {
        const auto file = sources.load_file( input );
        if ( !file )
        {
            diags.report( DiagnosticId::cannot_open_file, input ).help( "check that the path is right and the file is readable" );
            continue;
        }

        preprocess( sources, diags, interner, *file, defines, options );
    }

    if ( !diags.all().empty() ) std::print( stderr, "{}", renderer.render_all( diags ) );
    return diags.error_count() > 0 ? 1 : 0;
}
