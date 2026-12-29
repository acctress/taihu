#pragma once

import std;
import taihu.support;
import taihu.lex;
import taihu.pp;
import taihu.ast;
import taihu.parse;
import taihu.driver;

namespace taihu::test
{
    struct Buffer
    {
        support::SourceManager    sources;
        support::Interner         interner;
        support::DiagnosticEngine diags { sources };
        support::FileId           file;

        explicit Buffer( const std::string_view text ) : file { sources.add_file( "<test>", std::string { text } ) } { }

        Buffer( const Buffer& )             = delete;
        Buffer& operator= ( const Buffer& ) = delete;
        Buffer( Buffer&& )                  = delete;
        Buffer& operator= ( Buffer&& )      = delete;

        [[nodiscard]] std::string_view spelling( const lex::Token& token ) const
        {
            const auto [ owner, offset ] = sources.decompose( token.location );
            return sources.text( owner ).substr( offset, token.length );
        }

        [[nodiscard]] std::size_t reported( const support::DiagnosticId id ) const
        { return static_cast< std::size_t >( std::ranges::count( diags.all(), id, &support::Diagnostic::id ) ); }
    };

    struct Lexed : Buffer
    {
        std::vector< lex::Token > tokens;

        explicit Lexed( const std::string_view text, const lex::LexerOptions options = {} ) : Buffer { text }
        {
            lex::Lexer lexer { sources, file, diags, interner, options };
            for ( ;; )
            {
                tokens.push_back( lexer.next() );
                if ( tokens.back().is( lex::TokenKind::eof ) ) break;
            }
        }

        using Buffer::spelling;

        [[nodiscard]] std::string_view spelling( const std::size_t i ) const
        { return spelling( tokens.at( i ) ); }

        [[nodiscard]] std::vector< lex::TokenKind > kinds() const
        { return tokens | std::views::transform( &lex::Token::kind ) | std::ranges::to< std::vector >(); }
    };

    struct Preprocessed : Buffer
    {
        pp::Preprocessor          preprocessor;
        std::vector< lex::Token > tokens;

        explicit Preprocessed( const std::string_view text, const lex::LexerOptions options = {} ) :
            Buffer { text },
            preprocessor { sources, diags, interner, file, options }
        {
            for ( auto token = preprocessor.next(); !token.is( lex::TokenKind::eof ); token = preprocessor.next() )
                tokens.push_back( token );
        }

        [[nodiscard]] std::string text() const
        {
            std::string out;
            for ( const auto& token : tokens )
            {
                if ( !out.empty() ) out += ' ';
                out += preprocessor.spelling( token );
            }
            return out;
        }

        [[nodiscard]] std::string printed( const pp::PrintOptions options = {} ) const
        {
            pp::Printer printer { sources, preprocessor, options };
            for ( const auto& token : tokens ) printer.add( token );
            return printer.finish();
        }
    };

    struct Parsed : Buffer
    {
        pp::Preprocessor                 preprocessor;
        ast::ASTCtx                      ctx;
        std::vector< ast::FunctionDecl > functions;

        explicit Parsed( const std::string_view text ) :
            Buffer {
                text
        },
            preprocessor { sources, diags, interner, file },
            ctx { sources },
            functions { parse::Parser { preprocessor, ctx, diags, interner }.parse() }
        {
        }
    };

    struct Program
    {
        int         compiled {};
        int         exit_code {};
        int         jit_exit_code {};
        std::string output;

        explicit Program( const std::string_view text, const std::string_view options = {} )
        {
            const driver::TempDir temp;
            const auto            source = temp.path() / "test.c";
            const auto            exe    = temp.path() / "test.exe";
            const auto            log    = temp.path() / "log.txt";

            std::ofstream { source, std::ios::binary } << text;
            compiled = run( std::format( "\"{}\" {} \"{}\" -o \"{}\"", TAIHU_EXE, options, source.string(), exe.string() ), log );
            if ( compiled != 0 ) return;

            jit_exit_code = run( std::format( "\"{}\" run {} \"{}\"", TAIHU_EXE, options, source.string() ), log );
            exit_code     = run( std::format( "\"{}\"", exe.string() ), log );
        }

    private:
        int run( const std::string& command, const std::filesystem::path& log )
        {
            const auto    code = std::system( std::format( "\"{} > \"{}\" 2>&1\"", command, log.string() ).c_str() );
            std::ifstream file { log, std::ios::binary };
            output.assign( std::istreambuf_iterator< char > { file }, {} );
            return code;
        }
    };
} // namespace taihu::test
