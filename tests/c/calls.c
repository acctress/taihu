int putchar(int c);
int helper(void);

int main(void)
{
    putchar('0' + helper());
    putchar('\n');
    return 0;
}
