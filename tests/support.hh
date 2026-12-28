#pragma once

import std;
import taihu.support;
import taihu.lex;
import taihu.pp;

namespace taihu::test
{
    struct Buffer
    {
        support::SourceManager   sources;
        support::Interner        interner;
        support::DiagnosticEngine diags { sources };
        support::FileId          file;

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
        {
            return tokens | std::views::transform( &lex::Token::kind ) | std::ranges::to< std::vector >();
        }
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
} // namespace taihu::test
