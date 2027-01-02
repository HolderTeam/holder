# Scripts

Scripts are small programs that work with the cards in this project. They are written in Python.

## Making one

Press **New Script**. Holder makes a card for it, with an example to change. The code goes in a block that starts with ```` ```python ```` and ends with ```` ``` ````. What you write above it describes the script.

In the code, `Holder()` opens Holder, and `PROJECT` is the ID of the project the script is in.

## Running one

Open the script and press **Run**. The first time, Holder asks whether to allow it on this computer. Once allowed, a script can do anything you can: read and change your cards and files, and use the internet. Only allow a script if you trust where it came from.

If you change the code of an allowed script on its page, you can run it right away. If the code changes in any other way, such as on another device, Holder shows you what is different and asks again. What you allow stays on this computer. It doesn't travel with the project.

You can go on working while a script runs. If you close Holder, the script still finishes. If you press **Stop**, what it has already done stays.

Holder stops a script that prints more than 10 MB.

If a script uses several processes, put its work under `if __name__ == "__main__":`. The other processes don't have `PROJECT`, so pass it to them.

## Seeing what it did

Each run is listed under **Runs**, with what the script printed and the code that ran. The latest 50 runs of each script are kept, on this computer only.

If a script saves files, give it a full path, such as `/home/me/result.csv`. What it saves with just a name lands in the run's own folder, and is deleted along with that run.
