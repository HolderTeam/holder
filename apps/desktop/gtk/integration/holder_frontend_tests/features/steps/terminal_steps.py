from behave import then, when


@when("I show the terminal")
@when("I hide the terminal")
def step_toggle_terminal(context):
    context.driver.toggle_terminal()


@then("I should see the terminal")
def step_terminal_visible(context):
    assert context.driver.terminal_is_visible(), "Expected the terminal to be visible"


@then("I should not see the terminal")
def step_terminal_hidden(context):
    assert context.driver.terminal_is_hidden(), "Expected the terminal to be hidden"
