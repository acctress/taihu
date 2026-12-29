module;

#include <cstdio>

export module taihu.driver;
import std;
import taihu.support;

namespace taihu::driver
{
    inline constexpr support::Style success_style { .fg = support::Color::rgb( 170, 230, 175 ) };
    inline constexpr support::Style failure_style { .fg = support::Color::rgb( 255, 140, 150 ) };
    inline constexpr support::Style detail_style { .fg = support::Color::rgb( 170, 165, 195 ) };

    [[nodiscard]] std::string duration_text( const std::chrono::nanoseconds time )
    {
        const auto us = std::chrono::duration_cast< std::chrono::microseconds >( time ).count();
        if ( us < 1'000 ) return std::format( "{}us", us );
        if ( us < 1'000'000 ) return std::format( "{}ms", us / 1'000 );
        return std::format( "{:.1f}s", static_cast< double >( us ) / 1'000'000 );
    }
} // namespace taihu::driver

export namespace taihu::driver
{
    struct Step
    {
        std::string              name;
        bool                     succeeded {};
        std::chrono::nanoseconds time {};
        std::vector< Step >      children;
    };

    template < std::invocable< Step& > Work >
    bool run( std::vector< Step >& steps, std::string name, Work&& work )
    {
        Step       step { .name = std::move( name ) };
        const auto start = std::chrono::steady_clock::now();
        step.succeeded   = work( step );
        step.time        = std::chrono::steady_clock::now() - start;
        steps.push_back( std::move( step ) );
        return steps.back().succeeded;
    }

    class Summary
    {
    public:
        explicit Summary( const support::Painter& painter ) : m_painter { painter } { }

        [[nodiscard]] std::string render( const std::span< const Step > steps )
        {
            for ( const auto& step : steps ) add( step, "", "" );

            auto head = std::format( "Build Summary: {}/{} steps succeeded", m_succeeded, m_total );
            if ( m_failed > 0 ) std::format_to( std::back_inserter( head ), "; {} failed", m_failed );
            return head + '\n' + m_out;
        }

    private:
        const support::Painter& m_painter;
        std::string             m_out;
        std::size_t             m_total {};
        std::size_t             m_succeeded {};
        std::size_t             m_failed {};

        void add( const Step& step, const std::string& prefix, const std::string& indent )
        {
            const bool blocked = !step.succeeded && !std::ranges::all_of( step.children, &Step::succeeded );

            ++m_total;
            if ( step.succeeded ) ++m_succeeded;
            else if ( !blocked )
                ++m_failed;

            m_out += prefix + step.name + ' ';
            if ( step.succeeded ) m_painter.paint_into( m_out, "success", success_style );
            else
                m_painter.paint_into( m_out, blocked ? "transitive failure" : "failure", failure_style );
            if ( !blocked )
            {
                m_out += ' ';
                m_painter.paint_into( m_out, duration_text( step.time ), detail_style );
            }
            m_out += '\n';

            for ( std::size_t i {}; i < step.children.size(); ++i )
                add( step.children[ i ], indent + "+- ", indent + ( i + 1 == step.children.size() ? "   " : "|  " ) );
        }
    };

    inline constexpr std::array< std::string_view, 3 > linkers { "lld-link", "clang", "gcc" };

    [[nodiscard]] std::optional< std::filesystem::path > find_linker()
    {
        const auto path = support::environment( "PATH" ).value_or( "" );
        for ( const auto name : linkers )
            for ( const auto folder : path | std::views::split( ';' ) )
            {
                auto            candidate = std::filesystem::path { std::string_view { folder } } / std::format( "{}.exe", name );
                std::error_code error;
                if ( candidate.is_absolute() && std::filesystem::is_regular_file( candidate, error ) ) return candidate;
            }
        return std::nullopt;
    }

    [[nodiscard]] bool link( const std::filesystem::path& linker, const std::span< const std::filesystem::path > objects,
                             const std::filesystem::path& output, const bool verbose = false )
    {
        auto command = std::format( "\"{}\"", linker.string() );
        for ( const auto& object : objects ) std::format_to( std::back_inserter( command ), " \"{}\"", object.string() );

        if ( linker.stem() == "lld-link" )
            std::format_to( std::back_inserter( command ), " \"/out:{}\" /nologo /defaultlib:libcmt /defaultlib:oldnames",
                            output.string() );
        else
            std::format_to( std::back_inserter( command ), " -o \"{}\"", output.string() );

        if ( verbose ) std::println( stderr, "linking with {}\n{}", linker.stem().string(), command );
        return std::system( std::format( "\"{}\"", command ).c_str() ) == 0;
    }

    class TempDir
    {
    public:
        TempDir()
        {
            do m_path = std::filesystem::temp_directory_path() / std::format( "taihu-{:08x}", std::random_device {}() );
            while ( !std::filesystem::create_directory( m_path ) );
        }

        ~TempDir()
        {
            std::error_code error;
            std::filesystem::remove_all( m_path, error );
        }

        TempDir( const TempDir& )             = delete;
        TempDir& operator= ( const TempDir& ) = delete;

        [[nodiscard]] const std::filesystem::path& path() const noexcept
        { return m_path; }

    private:
        std::filesystem::path m_path;
    };
} // namespace taihu::driver