export module taihu.support:diagnostics;
import std;
import :source;
import :enums;

export namespace taihu::support
{
    enum class Severity : std::uint8_t
    {
        note,
        warning,
        error,
        fatal
    };

    template <>
    struct EnumNames< Severity >
    {
        static constexpr std::array names { "note", "warning", "error", "fatal error" };
    };

    enum class DiagnosticId : std::uint16_t
    {
        unterminated_comment,
        missing_terminating_quote,
        incomplete_universal_character,
        invalid_universal_character,
        empty_char_constant,
        cannot_open_file,
        missing_macro_name,
        macro_name_not_identifier,
        macro_redefined,
        missing_space_after_macro_name,
        unknown_directive,
        extra_tokens_after_directive,
        vertical_space_in_directive,
        va_args_outside_variadic,
        hash_hash_at_edge,
        expected_parameter,
        duplicate_parameter,
        unclosed_parameter_list,
        unterminated_macro_call,
        macro_argument_count,
        stringify_needs_parameter,
        invalid_stringify,
        invalid_paste,
        va_opt_needs_parens,
        nested_va_opt,
        include_not_found,
        bad_include,
        include_too_deep,
        bad_if_expression,
        if_division_by_zero,
        unterminated_conditional,
        unmatched_conditional,
        else_after_else,
        error_directive,
        warning_directive,
        defined_needs_name,
        expected_expression,
        expected_token,
        invalid_digit,
        invalid_suffix,
        integer_too_large,
        unsupported_literal,
        incompatible_string_prefixes,
        undeclared_identifier,
        invalid_operands,
        invalid_unary_operand,
        invalid_subscript,
        incompatible_conditional,
        expected_name,
        already_declared,
        not_assignable,
        assign_to_const,
        invalid_type,
        outside_loop,
        expected_type,
        conflicting_types,
        already_defined,
        not_a_function,
        wrong_argument_count,
        wrong_return,
        no_value,
        void_variable,
        codegen_failed,
        link_failed,
        no_linker,
        count
    };

    template <>
    struct EnumNames< DiagnosticId >
    {
        static constexpr std::array names {
            "unterminated_comment",
            "missing_terminating_quote",
            "incomplete_universal_character",
            "invalid_universal_character",
            "empty_char_constant",
            "cannot_open_file",
            "missing_macro_name",
            "macro_name_not_identifier",
            "macro_redefined",
            "missing_space_after_macro_name",
            "unknown_directive",
            "extra_tokens_after_directive",
            "vertical_space_in_directive",
            "va_args_outside_variadic",
            "hash_hash_at_edge",
            "expected_parameter",
            "duplicate_parameter",
            "unclosed_parameter_list",
            "unterminated_macro_call",
            "macro_argument_count",
            "stringify_needs_parameter",
            "invalid_stringify",
            "invalid_paste",
            "va_opt_needs_parens",
            "nested_va_opt",
            "include_not_found",
            "bad_include",
            "include_too_deep",
            "bad_if_expression",
            "if_division_by_zero",
            "unterminated_conditional",
            "unmatched_conditional",
            "else_after_else",
            "error_directive",
            "warning_directive",
            "defined_needs_name",
            "expected_expression",
            "expected_token",
            "invalid_digit",
            "invalid_suffix",
            "integer_too_large",
            "unsupported_literal",
            "incompatible_string_prefixes",
            "undeclared_identifier",
            "invalid_operands",
            "invalid_unary_operand",
            "invalid_subscript",
            "incompatible_conditional",
            "expected_name",
            "already_declared",
            "not_assignable",
            "assign_to_const",
            "invalid_type",
            "outside_loop",
            "expected_type",
            "conflicting_types",
            "already_defined",
            "not_a_function",
            "wrong_argument_count",
            "wrong_return",
            "no_value",
            "void_variable",
            "codegen_failed",
            "link_failed",
            "no_linker",
        };
    };

    static_assert( EnumNames< DiagnosticId >::names.size() == static_cast< std::size_t >( DiagnosticId::count ) );

    struct DiagnosticInfo
    {
        DiagnosticId     id;
        Severity         severity;
        std::string_view code;
        std::string_view group;
        std::string_view message;
    };

    struct Label
    {
        SourceRange range {};
        std::string text;
        bool        primary {};
    };

    struct Edit
    {
        SourceRange range {};
        std::string replacement;
    };

    enum class Applicability : std::uint8_t
    {
        certain,
        likely,
        placeholder
    };

    template <>
    struct EnumNames< Applicability >
    {
        static constexpr std::array names { "certain", "likely", "placeholder" };
    };

    struct Suggestion
    {
        Applicability       applicability {};
        std::string         message;
        std::vector< Edit > edits;
    };

    struct Diagnostic
    {
        DiagnosticId               id {};
        Severity                   severity {};
        std::string                message;
        std::vector< Label >       labels;
        std::vector< std::string > help;
        std::vector< std::string > notes;
        std::vector< Suggestion >  suggestions;
    };

    inline constexpr std::array< DiagnosticInfo, static_cast< std::size_t >( DiagnosticId::count ) > diagnostic_catalog {
        {
         { DiagnosticId::unterminated_comment, Severity::error, "E0001", "", "this comment is never closed" },
         { DiagnosticId::missing_terminating_quote, Severity::error, "E0002", "", "missing closing `{}` for this {}" },
         { DiagnosticId::incomplete_universal_character, Severity::error, "E0003", "", "`\\{}` needs {} hexadecimal digits but has {}" },
         { DiagnosticId::invalid_universal_character, Severity::error, "E0004", "", "`{}` is not allowed in {}" },
         { DiagnosticId::empty_char_constant, Severity::error, "E0005", "", "this character constant is empty" },
         { DiagnosticId::cannot_open_file, Severity::error, "E0104", "", "cannot open `{}`" },
         { DiagnosticId::missing_macro_name, Severity::error, "E0200", "", "`#{}` needs a macro name" },
         { DiagnosticId::macro_name_not_identifier, Severity::error, "E0201", "", "a macro name must be an identifier" },
         { DiagnosticId::macro_redefined, Severity::error, "E0202", "", "`{}` is redefined with a different replacement list" },
         { DiagnosticId::missing_space_after_macro_name, Severity::error, "E0203", "",
              "an object-like macro needs white space after its name" },
         { DiagnosticId::unknown_directive, Severity::error, "E0204", "", "unknown directive `#{}`" },
         { DiagnosticId::extra_tokens_after_directive, Severity::error, "E0205", "", "extra tokens after `#{}`" },
         { DiagnosticId::vertical_space_in_directive, Severity::error, "E0206", "",
              "only spaces and tabs may separate the tokens of a directive" },
         { DiagnosticId::va_args_outside_variadic, Severity::error, "E0207", "",
              "`{}` can only appear in a function-like macro that takes `...`" },
         { DiagnosticId::hash_hash_at_edge, Severity::error, "E0208", "", "`##` cannot be at the {} of a replacement list" },
         { DiagnosticId::expected_parameter, Severity::error, "E0209", "", "expected a parameter name" },
         { DiagnosticId::duplicate_parameter, Severity::error, "E0210", "", "`{}` is already a parameter of this macro" },
         { DiagnosticId::unclosed_parameter_list, Severity::error, "E0211", "", "expected `,` or `)` in the parameter list" },
         { DiagnosticId::unterminated_macro_call, Severity::error, "E0212", "", "the call to `{}` has no closing `)`" },
         { DiagnosticId::macro_argument_count, Severity::error, "E0213", "", "`{}` takes {} but was given {}" },
         { DiagnosticId::stringify_needs_parameter, Severity::error, "E0214", "",
              "`#` must be followed by a parameter in a function-like macro" },
         { DiagnosticId::invalid_stringify, Severity::error, "E0215", "", "`#` does not make a valid string literal here" },
         { DiagnosticId::invalid_paste, Severity::error, "E0216", "", "pasting `{}` and `{}` does not give a valid token" },
         { DiagnosticId::va_opt_needs_parens, Severity::error, "E0217", "", "`__VA_OPT__` must be followed by `(` and a matching `)`" },
         { DiagnosticId::nested_va_opt, Severity::error, "E0218", "", "`__VA_OPT__` cannot appear inside another `__VA_OPT__`" },
         { DiagnosticId::include_not_found, Severity::error, "E0219", "", "cannot find `{}`" },
         { DiagnosticId::bad_include, Severity::error, "E0220", "", "`#include` expects \"file\" or <file>" },
         { DiagnosticId::include_too_deep, Severity::error, "E0221", "", "`#include` is nested more than {} files deep" },
         { DiagnosticId::bad_if_expression, Severity::error, "E0222", "", "invalid expression in `#{}`" },
         { DiagnosticId::if_division_by_zero, Severity::error, "E0223", "", "division by zero in `#{}`" },
         { DiagnosticId::unterminated_conditional, Severity::error, "E0224", "", "`#{}` is never closed by `#endif`" },
         { DiagnosticId::unmatched_conditional, Severity::error, "E0225", "", "`#{}` without a matching `#if`" },
         { DiagnosticId::else_after_else, Severity::error, "E0226", "", "`#{}` after `#else`" },
         { DiagnosticId::error_directive, Severity::error, "E0227", "", "{}" },
         { DiagnosticId::warning_directive, Severity::warning, "W0228", "", "{}" },
         { DiagnosticId::defined_needs_name, Severity::error, "E0229", "", "`defined` must be followed by a macro name" },
         { DiagnosticId::expected_expression, Severity::error, "E0300", "", "expected an expression" },
         { DiagnosticId::expected_token, Severity::error, "E0301", "", "expected `{}`" },
         { DiagnosticId::invalid_digit, Severity::error, "E0302", "", "invalid digit `{}` in {} constant" },
         { DiagnosticId::invalid_suffix, Severity::error, "E0303", "", "invalid suffix `{}` on {} constant" },
         { DiagnosticId::integer_too_large, Severity::error, "E0304", "", "`{}` is too large for any integer type" },
         { DiagnosticId::unsupported_literal, Severity::error, "E0305", "", "{} are not supported yet" },
         { DiagnosticId::incompatible_string_prefixes, Severity::error, "E0306", "", "cannot join `{}` and `{}` string literals" },
         { DiagnosticId::undeclared_identifier, Severity::error, "E0307", "", "use of undeclared identifier `{}`" },
         { DiagnosticId::invalid_operands, Severity::error, "E0308", "", "invalid operands to `{}` (`{}` and `{}`)" },
         { DiagnosticId::invalid_unary_operand, Severity::error, "E0309", "", "invalid operand to `{}` (`{}`)" },
         { DiagnosticId::invalid_subscript, Severity::error, "E0310", "", "`[]` needs a pointer and an integer (`{}` and `{}`)" },
         { DiagnosticId::incompatible_conditional, Severity::error, "E0311", "", "incompatible operand types in `?:` (`{}` and `{}`)" },
         { DiagnosticId::expected_name, Severity::error, "E0312", "", "expected a name" },
         { DiagnosticId::already_declared, Severity::error, "E0313", "", "`{}` is already declared in this scope" },
         { DiagnosticId::not_assignable, Severity::error, "E0314", "", "only a variable can be assigned to" },
         { DiagnosticId::assign_to_const, Severity::error, "E0315", "", "cannot assign to `{}` because it is `const`" },
         { DiagnosticId::invalid_type, Severity::error, "E0316", "", "these words do not name a type" },
         { DiagnosticId::outside_loop, Severity::error, "E0317", "", "`{}` must be inside a loop" },
         { DiagnosticId::expected_type, Severity::error, "E0318", "", "expected a type" },
         { DiagnosticId::conflicting_types, Severity::error, "E0319", "", "`{}` is already declared with a different type" },
         { DiagnosticId::already_defined, Severity::error, "E0320", "", "`{}` is already defined" },
         { DiagnosticId::not_a_function, Severity::error, "E0321", "", "`{}` is not a function" },
         { DiagnosticId::wrong_argument_count, Severity::error, "E0322", "", "wrong number of arguments for `{}`" },
         { DiagnosticId::wrong_return, Severity::error, "E0323", "", "wrong `return` for `{}`, which returns `{}`" },
         { DiagnosticId::no_value, Severity::error, "E0324", "", "a `void` expression has no value to use" },
         { DiagnosticId::void_variable, Severity::error, "E0325", "", "a variable cannot have type `void`" },
         { DiagnosticId::codegen_failed, Severity::error, "E0400", "", "{}" },
         { DiagnosticId::link_failed, Severity::error, "E0401", "", "linking `{}` failed" },
         { DiagnosticId::no_linker, Severity::error, "E0402", "", "no linker found, looked for `lld-link`, `clang` and `gcc`" },
         }
    };

    static_assert(
        []
        {
            for ( std::size_t i {}; i < diagnostic_catalog.size(); ++i )
                if ( static_cast< std::size_t >( diagnostic_catalog[ i ].id ) != i ) return false;
            return true;
        }() );

    class DiagnosticEngine;

    class DiagnosticBuilder
    {
    public:
        DiagnosticBuilder( DiagnosticEngine& engine, Diagnostic diagnostic );
        ~DiagnosticBuilder();

        DiagnosticBuilder( const DiagnosticBuilder& )             = delete;
        DiagnosticBuilder& operator= ( const DiagnosticBuilder& ) = delete;

        DiagnosticBuilder& primary( SourceRange range, std::string text = {} );
        DiagnosticBuilder& secondary( SourceRange range, std::string text );
        DiagnosticBuilder& help( std::string text );
        DiagnosticBuilder& note( std::string text );
        DiagnosticBuilder& suggest( Applicability applicability, std::string message, std::vector< Edit > edits );

    private:
        DiagnosticEngine& m_engine;
        Diagnostic        m_diagnostic;
    };

    class DiagnosticEngine
    {
    public:
        explicit DiagnosticEngine( const SourceManager& sources ) : m_sources { sources } { }

        template < typename... Args >
        DiagnosticBuilder report( const DiagnosticId id, Args&&... args )
        {
            const auto& info = diagnostic_catalog[ static_cast< std::size_t >( id ) ];
            auto        text = std::vformat( info.message, std::make_format_args( args... ) );
            return DiagnosticBuilder {
                *this,
                { .id = id, .severity = info.severity, .message = std::move( text ) }
            };
        }

        [[nodiscard]] std::size_t error_count() const noexcept
        { return m_errors; }

        [[nodiscard]] std::span< const Diagnostic > all() const noexcept
        { return m_diagnostics; }

        [[nodiscard]] const SourceManager& sources() const noexcept
        { return m_sources; }

        void mute( const bool v ) noexcept
        { m_muted = v; }

    private:
        friend class DiagnosticBuilder;

        const SourceManager&      m_sources;
        std::vector< Diagnostic > m_diagnostics;
        std::size_t               m_errors {};
        bool                      m_muted {};

        void emit( Diagnostic&& diagnostic )
        {
            if ( m_muted ) return;
            if ( diagnostic.severity >= Severity::error ) ++m_errors;
            m_diagnostics.emplace_back( std::move( diagnostic ) );
        }
    };

    DiagnosticBuilder::DiagnosticBuilder( DiagnosticEngine& engine, Diagnostic diagnostic ) :
        m_engine { engine },
        m_diagnostic { std::move( diagnostic ) }
    {
    }

    DiagnosticBuilder::~DiagnosticBuilder()
    { m_engine.emit( std::move( m_diagnostic ) ); }

    DiagnosticBuilder& DiagnosticBuilder::primary( const SourceRange range, std::string text )
    {
        m_diagnostic.labels.emplace_back( range, std::move( text ), true );
        return *this;
    }

    DiagnosticBuilder& DiagnosticBuilder::secondary( const SourceRange range, std::string text )
    {
        m_diagnostic.labels.emplace_back( range, std::move( text ), false );
        return *this;
    }

    DiagnosticBuilder& DiagnosticBuilder::help( std::string text )
    {
        m_diagnostic.help.emplace_back( std::move( text ) );
        return *this;
    }

    DiagnosticBuilder& DiagnosticBuilder::note( std::string text )
    {
        m_diagnostic.notes.emplace_back( std::move( text ) );
        return *this;
    }

    DiagnosticBuilder& DiagnosticBuilder::suggest( const Applicability applicability, std::string message, std::vector< Edit > edits )
    {
        m_diagnostic.suggestions.emplace_back( applicability, std::move( message ), std::move( edits ) );
        return *this;
    }
} // namespace taihu::support