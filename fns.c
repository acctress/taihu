int putchar(int c);

long long add(int a, long long b) { return a + b; }

void digit(int n) { putchar( '0' + n ); }

int main(void)
{
    digit(add(3, 4));
    return 0;
}