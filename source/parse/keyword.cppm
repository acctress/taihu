export module taihu.parse:keyword;
import std;
import taihu.support;

export namespace taihu::parse
{
    enum class Keyword : std::uint8_t
    {
        none,
        const_,
        bool_,
        old_bool,
        char_,
        short_,
        int_,
        long_,
        signed_,
        unsigned_,
        void_,
        true_,
        false_,
        return_,
        if_,
        else_,
        while_,
        do_,
        for_,
        break_,
        continue_,
        count
    };
} // namespace taihu::parse

export namespace taihu::support
{
    template <>
    struct EnumNames< parse::Keyword >
    {
        static constexpr std::array names { "",     "const",  "bool",     "_Bool", "char", "short", "int",
                                            "long", "signed", "unsigned", "void",  "true", "false", "return",
                                            "if",   "else",   "while",    "do",    "for",  "break", "continue" };
    };

    static_assert( EnumNames< parse::Keyword >::names.size() == static_cast< std::size_t >( parse::Keyword::count ) );
} // namespace taihu::support

export namespace taihu::parse
{
    class Keywords
    {
    public:
        explicit Keywords( support::Interner& interner )
        {
            for ( auto i = 1uz; i < static_cast< std::size_t >( Keyword::count ); ++i )
            {
                const auto keyword = static_cast< Keyword >( i );
                m_table.emplace( interner.intern( support::enum_name( keyword ) ), keyword );
            }
        }

        [[nodiscard]] Keyword find( const support::Symbol* symbol ) const
        {
            const auto found = m_table.find( symbol );
            return found == m_table.end() ? Keyword::none : found->second;
        }

    private:
        std::unordered_map< const support::Symbol*, Keyword > m_table;
    };
} // namespace taihu::parse