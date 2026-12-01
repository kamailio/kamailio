# TestCase: Loggers

Example of using loggers in Python:

```
loadmodule "app_python3.so"
modparam("app_python3", "script_name", "/path/to/Loggers.py")
modparam("app_python3", "mod_init_function", "mod_init")
modparam("app_python3", "child_init_method", "child_init")

...

route
{
    python_exec("TestLoggers", "Test Message\n");
    ...
}
```
