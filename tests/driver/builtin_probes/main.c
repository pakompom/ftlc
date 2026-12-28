#if __has_builtin(__builtin_available) || __has_builtin(__builtin_stack_address) || __has_builtin(__builtin_assoc_barrier)
#error Unsupported platform builtin selected instead of the fallback
#endif
#if __has_builtin(__builtin_unknown_operation) || __has_builtin(__builtin_stdc_unknown) || __has_builtin(__builtin_sfoo_overflow)
#error Unknown names are not builtins
#endif
#if __has_builtin(__builtin_source_location) != defined(__cplusplus) || __has_builtin(__builtin_choose_expr) == defined(__cplusplus)
#error The active language determines which expressions the parser accepts
#endif

// Headers select a declaration by pasting a feature probe onto its name.
#define PICK_IMPL(n) branch_##n
#define PICK(n) PICK_IMPL(n)
enum { branch_0 = 0, branch_1 = 1 };

int main(void) {
    if (!PICK(__has_attribute(visibility)) || !PICK(__has_builtin(__builtin_strlen))
        || PICK(__has_extension(unknown_feature))) return 2;
#ifdef __cplusplus
    if (!PICK(__has_feature(cxx_rtti))) return 3;
#endif
#if __has_builtin(__builtin_constant_p) && __has_builtin(__builtin_strlen) && __has_builtin(__builtin_smul_overflow)
    int value;
    return !__builtin_constant_p(42) || __builtin_smul_overflow(__builtin_strlen("abcdef"), 7, &value) || value != 42;
#else
    return 1;
#endif
}
