# Code Examples

Here are some short examples covering different syntax highlighting features: keywords, strings, comments, numbers, types, operators and indentation.

### Python

```python
def main():
    """Some exciting action."""
    for i in range(10):
        print(f"Hello world {i}")

if __name__ == "__main__":
    main()
```

### JavaScript

```javascript
// Greet the user
const greet = (name = "World") => {
    console.log(`Hello, ${name}!`);
};

greet("Holder");
```

### TypeScript

```typescript
interface Card {
    id: number;
    title: string;
    archived: boolean;
}

const card: Card = {
    id: 42,
    title: "Hello world",
    archived: false
};
```

### C

```c
#include <stdio.h>

#define MAX_CARDS 100

int main(void) {
    // Print a friendly message
    printf("Hello world!\n");
    return 0;
}
```

### C++

```cpp
#include <iostream>
#include <string>

class Card {
public:
    std::string title = "Hello world";

    void display() const {
        std::cout << title << std::endl;
    }
};
```

### Rust

```rust
fn main() {
    let cards = vec!["Home", "Work", "Personal"];

    for card in &cards {
        println!("Project: {}", card);
    }
}
```

### Go

```go
package main

import "fmt"

func main() {
    for i := 0; i < 10; i++ {
        fmt.Printf("Card %d\n", i)
    }
}
```

### Kotlin

```kotlin
data class Card(
    val title: String,
    val archived: Boolean = false
)

fun main() {
    val card = Card("Hello world")
    println(card.title)
}
```

### Swift

```swift
struct Card {
    let title: String
    var archived: Bool = false
}

let card = Card(title: "Hello world")
print(card.title)
```

### Java

```java
public class Main {
    public static void main(String[] args) {
        String message = "Hello world";
        System.out.println(message);
    }
}
```

### Ruby

```ruby
# A simple greeting
def greet(name = "World")
  puts "Hello, #{name}!"
end

greet("Holder")
```

### PHP

```php
<?php

function greet(string $name): string {
    return "Hello, {$name}!";
}

echo greet("Holder");
```

### Bash

```bash
#!/bin/bash

PROJECT="holder"

# Build the project
if [ -d "$PROJECT" ]; then
    cd "$PROJECT"
    make -j4
else
    echo "Project not found" >&2
    exit 1
fi
```

### SQL

```sql
-- Find recently modified cards
SELECT id, title, updated_at
FROM cards
WHERE archived = FALSE
  AND title LIKE '%hello%'
ORDER BY updated_at DESC
LIMIT 10;
```

### HTML

```html
<!DOCTYPE html>
<html lang="en">
    <head>
        <title>Holder</title>
    </head>
    <body>
        <h1>Hello world</h1>
        <p>Your knowledge belongs to you.</p>
    </body>
</html>
```

### CSS

```css
/* Card appearance */
.card {
    background-color: #fafafa;
    border: 1px solid #dddddd;
    border-radius: 8px;
    padding: 1rem;
}

.card:hover {
    background-color: #eeeeee;
}
```

### JSON

```json
{
    "title": "Hello world",
    "id": 42,
    "archived": false,
    "description": null,
    "tags": ["example", "testing"],
    "metadata": {
        "version": 1.0
    }
}
```

### YAML

```yaml
# Application configuration
application:
  name: Holder
  version: 0.2.6
  debug: false
  platforms:
    - linux
    - macos
    - windows
    - android
```

### TOML

```toml
[project]
name = "holder"
version = "0.2.6"

[settings]
encrypted = true
auto_sync = false
max_connections = 10
```

### Lua

```lua
local cards = {"Home", "Work", "Personal"}

for index, title in ipairs(cards) do
    print(index .. ": " .. title)
end
```

### Haskell

```haskell
-- Calculate the factorial of a number
factorial :: Integer -> Integer
factorial 0 = 1
factorial n = n * factorial (n - 1)

main :: IO ()
main = print (factorial 5)
```

### Lisp

```lisp
(defun factorial (n)
  (if (<= n 1)
      1
      (* n (factorial (- n 1)))))

(print (factorial 5))
```

### Diff

```diff
 def main():
-    print("Hello world")
+    print("Hello Holder")
+    return 0
```

### Plain text

```text
holder/
├── core/
├── daemon/
├── desktop/
├── android/
├── python/
└── website/
```

### No language specified

```
This block has no language identifier.
    Indented text
        Further indented text
    1234567890
    !@#$%^&*()
    <html> & "quotes"
    α β γ → ∞ ✓
```

### Long line (horizontal scrolling test)

```python
result = some_extremely_long_function_name(first_argument="This is a deliberately long string to test whether the code block wraps, clips or scrolls horizontally when the content exceeds the available width of the card.")
```

### Markdown inside a code block (nested fence test)

````markdown
# Example document

This is **bold** and this is *italic*.

```python
print("A nested code block")
```

- First item
- Second item
````
