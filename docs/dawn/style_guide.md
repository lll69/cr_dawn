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

### Shadowing Prevention
In general, when renaming a variable is necessary to prevent shadowing (e.g., in lambdas or nested scopes), an underscore suffix (`_`) should be used.

```cpp
auto lambda = [foo](int foo_) {
    // use foo_ to avoid shadowing foo
};
```

### Constructor Parameters
We decide to keep (`-Wno-shadow-field-in-constructor`), so that constructor parameters should not be impacted by the shadwoing issue given that they happen in structs and is mostly harmless.
