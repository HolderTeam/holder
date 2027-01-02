# Syncing

A project marked **Only on this device** in the project list has no other copy. Syncing keeps one on a server, so you can lose this device without losing your cards. Nobody else is given access: sharing is a separate step.

To see how a project syncs, open **Project Settings…** in the ⋮ menu beside it and choose **Sync**. **Sync Now** is there too, though Holder syncs by itself every few minutes.

## Keep every project safe

Open **Preferences** in the ☰ menu (on a Mac, **Settings…** in the **Holder** menu), choose **Sync**, then **Keep Your Cards Safe**. It sets up syncing for all your projects in one go:

- **GitHub.** Sign in, and Holder makes a private repository for each project.
- **GitLab.** Copy this computer's public key, add it to your GitLab account and enter your username. Clear the key's expiration date, or syncing stops on that day.
- **Another Git server.** Add the key to your account there and enter your account's SSH address, such as `git@example.com:alice`. If the server doesn't let Holder make repositories, make an empty, private one for each project and paste their addresses.

If a key has a passphrase, load it with `ssh-add` first.

After that, new encrypted projects go to the same place by themselves. To stop that, turn on **Keep new projects only on this device** in **Preferences**, under **Sync**. A project that isn't encrypted only goes there when you choose it, as the server can read it. A project you make while you're offline goes there later. None of this happens when you made Home's repository yourself. On GitHub, Holder also has to be signed in to the account that Home is in.

On a new computer, GitLab or your own server has to let that computer in too. Open your recovery file, and Holder shows you the key to add. Make sure you can sign in there without the old computer.

## Use a repository of your own

You can choose the repository for one project. In its **Project Settings…**, under **Sync**, press **Connect…**, or **Change…** if it already syncs:

1. Make an empty, private repository on your server.
2. Press **Copy** beside this computer's key and add the key to your account there. If there is no key yet, press **Make a Key** first.
3. Enter the repository's SSH address, such as `git@example.com:alice/notes.git`, and press **Connect**.

For a repository on GitHub you can paste its web address too. If you've signed in to GitHub, it doesn't need the key.

After a change, the copy on the old server stays there, but isn't kept up to date any more.

The first time this device connects to a server, Holder shows you the server's key. Check it against what the server's own page or its owner says before you trust it. If a server's key later changes, Holder doesn't connect: ask whoever runs it.

## Stop syncing

In **Project Settings…**, under **Sync**, press **Stop…**. The copy that is already on the server stays there, and your cards stay here.

## Two versions of a card

When a card is changed on two devices at once, Holder keeps both versions. They're listed in **Project Settings…**, under **Sync**. Press **Compare…** to choose one or combine them.

## What is and isn't safe

An encrypted project's cards are locked before they leave this device, so the server can't read them. Without a key, neither can you. If this is the only device with the project, open **Preferences** in the ☰ menu (on a Mac, **Settings…** in the **Holder** menu), choose **Sync**, save a recovery file and keep it somewhere else.

A project that isn't encrypted can be read by anyone who can open its repository.

Even when a project is encrypted, its server can see the project's name, who changed it and when, and how many cards and files it has. It sees each card, file and storage location only as an ID, never by name.

If you'd rather read a project's history with ordinary Git tools, turn on **Include card titles in Git history**: open **Project Settings…** in the ⋮ menu beside the project, and choose **Privacy**. The server can then read those names, for changes from then on. In Holder, **History** always shows the names.

Before an encrypted project first syncs, Holder takes the names out of its older history too, unless you've turned that setting on. Once a project has synced, the names its server already has stay there, even if you turn the setting off.

## Using Holder on another device

If you already use Holder somewhere else, your new device can take on the same Home, and your projects follow:

1. On the device you already use, make sure Home syncs.
2. There, open **Preferences** in the ☰ menu (on a Mac, **Settings…** in the **Holder** menu), choose **Sync** and save a recovery file.
3. On the new device, choose **I already use Holder…** under the projects, and choose that file. If you've already made something there, it's in **Preferences**, under **Sync**.

Only do this with a file you made yourself. Anything you've already written in the new device's own Home moves into it. If that Home already syncs, both Homes sync first, so you need to be online. Your other devices then change to the same Home by themselves the next time they sync, and bring along anything they hadn't sent. The old Home's repository stays on its server: Holder doesn't delete it.

## Projects that aren't on this device

Home remembers all your projects, so another device that has your Home gets them by itself. **Preferences**, under **Sync**, says which aren't here. **Show…** says why:

- **It was taken off this device.** Press **Bring Back**. If its folder is still here, so are its cards, even ones that never synced.
- **It has never synced.** Its cards are only on the device it was made on. Keep it safe there, and it will come here too.
- **Its cards couldn't be fetched.** Check your connection and the server, then press **Sync Now**.

## When GitHub won't let a project sync

A project on GitHub syncs as the person signed in to GitHub, or with an SSH key this device already has. When GitHub refuses it, Holder says so in **Project Settings…**, under **Sync**:

1. Sign in to GitHub with the account that was invited. The project then syncs by itself.
2. If that account can't open the repository, ask its owner to invite you, or sign in as the account they invited.

If you could sync before, the owner may have removed you. What's already on this device stays here.

Projects on other Git hosts don't use this.
