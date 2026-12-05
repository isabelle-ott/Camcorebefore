## GoogleTest的使用

本文档主要说明 GoogleTest 中 EXPECT 和 ASSERT 断言失败后的区别，并列出布尔判断、值比较和异常检查的常用写法。

#### 断言assertion：当断言执行失败时，GoogleTest会打印输出相关信息

- EXPECT_：EXPECT_生成非致命失败
- ASSERT_：ASSERT_生成致命失败，并终止当前函数

SUCCEED() 

表示成功的断言，当测试执行过程中没有任何断言失败，测试才会被认为成功。目前，GoogleTest的版本不会输出SUCCEED()断言的信息，但更新版本可能会包含此功能。

FAIL() 

表示一个致命失败，立即终止当前函数，只能在返回类型为void的函数中使用。

ADD_FAILURE() 

表示一个非致命失败，继续运行当前函数，适用于出现失败时继续执行后续代码的情况，有助于在一次测试中捕获多个错误。

ADD_FAILURE_AT( file_path , line_number) 

表示在指定的文件和行号处生成一个非致命失败，可以更精确地定位失败的原因，有助于更快地发现和修复问题。

本部分的断言可以使用匹配器来验证值。

EXPECT_THAT( value , matcher )

ASSERT_THAT( value , matcher )



```
#include <gmock/gmock.h>
using ::testing::StartsWith;
 
EXPECT_THAT(value1, StartsWith("Hello"));    / 验证value1是否以“Hello”开头
```





## Boolean Conditions(bool类型判断) 

本部分的断言可以测试bool类型的条件

EXPECT_FALSE( condition )

ASSERT_FALSE( condition )

用来验证condition是否为假。



EXPECT_TRUE( condition )

ASSERT_TRUE( condition )

用来验证condition是否为真。





## Binary Comparison(值比较)

本部分断言用来比较两个值，值也可以是string类型。

EXPECT_EQ( val1 , val2 )

ASSERT_EQ( val1 , val2 )

用来验证val1和val2是否相等。

EXPECT_NE( val1 , val2 )

ASSERT_NE( val1 , val2 )

用来验证val1和val2是否不相等。

EXPECT_LT( val1 , val2 )

ASSERT_LT( val1 , val2 )

用来验证val1< val2是否成立。

EXPECT_LE( val1 , val2 )

ASSERT_LE( val1 , val2 )

用来验证val1<= val2是否成立。

EXPECT_GT( val1 , val2 )

ASSERT_GT( val1 , val2 )

用来验证val1> val2是否成立。

EXPECT_GE( val1 , val2 )

ASSERT_GE( val1 , val2 )

用来验证val1>= val2是否成立。





## Exception Assertions(异常抛出检测)

本部分用来验证代码片段是否抛出异常，被测试的代码片段可以是复合语句，如下：

EXPECT_NO_THROW({

  int n = 5;            / 测试内部这些代码运行是否会抛出异常

  DoSomething(&n);

});

一键获取完整项目代码

cpp

EXPECT_THROW( statement , exception_type )

ASSERT_THROW( statement , exception_type )

用来验证某个语句(statement)是否抛出指定类型(exception_type)的异常。

EXPECT_ANY_THROW( statement )

ASSERT_ANY_THROW( statement )

用来验证某个语句(statement)是否抛出任何类型的异常。

EXPECT_NO_THROW( statement )

ASSERT_NO_THROW( statement )

用来验证某个语句(statement)是否没有抛出任何类型的异常。



