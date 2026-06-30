# Dawn C++ Style Guide

This document outlines the coding style and conventions for the Dawn project.

## Naming Conventions

### Class Members
Class members should be prefixed with `m` followed by a CamelCase name.

```cpp
class MyClass {
  private:
    uint32_t mMemberCount;
};
```

### Struct Members
Struct members should NOT have a prefix. Use camelCase naming.

```cpp
struct MyStruct {
    uint32_t memberCount;
};
```

### Constructor Parameters
To prevent shadowing (`-Wshadow`), constructor parameters should use an underscore suffix (`param_`).

### Shadowing Prevention
In general, when renaming a variable is necessary to prevent shadowing (e.g., in lambdas or nested scopes), an underscore suffix (`_`) should be used.

```cpp
auto lambda = [foo](int foo_) {
    // use foo_ to avoid shadowing foo
};
```


```cpp
class MyClass {
  public:
    explicit MyClass(uint32_t count_) : mMemberCount(count_) {}

  private:
    uint32_t mMemberCount;
};

struct MyStruct {
    explicit MyStruct(uint32_t count_) : memberCount(count_) {}

    uint32_t memberCount;
};
```
