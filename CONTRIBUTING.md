# Contributing to MihonQT

First off, thank you for considering contributing to MihonQT! It's people like you that make MihonQT such a great tool. This project is maintained by [fam007e](https://github.com/fam007e).

## How Can I Contribute?

### Reporting Bugs

- Use the **Bug report** issue template (it structures the description, reproduction steps, platform and version info).
- Use a clear and descriptive title for the issue to identify the problem.
- Describe the exact steps which reproduce the problem in as many details as possible.
- Provide specific examples to demonstrate the steps.
- Describe the behavior you observed after following the steps and explain precisely what is the problem with that behavior.
- Explain which behavior you expected to see instead and why.

### Suggesting Enhancements

- Use the **Feature request** issue template.
- Check [ROADMAP.md](ROADMAP.md) first — planned work is tracked there.
- Use a clear and descriptive title for the issue to identify the suggestion.
- Provide a step-by-step description of the suggested enhancement in as many details as possible.
- Provide specific examples to demonstrate the steps.
- Describe the current behavior and explain which behavior you expected to see instead and why.

### Pull Requests

- Fill in the required template.
- Ensure the build passes locally.
- Keep pull requests concise and focused on one change.
- Follow the existing code style of the project.
- For any questions, please open a GitHub Issue.

### Text Shown to the User

The interface is translated from catalogs under `translations/`, and a string
reaches them only through `tr()`:

- Wrap every string the user reads in `tr()`. Outside a class with
  `Q_OBJECT` — a free function, a header, or a class that only inherits from
  one that has it — write `QCoreApplication::translate("Context", "…")`.
  A bare `tr()` in such a class compiles, but it is the base class's: the
  program asks for `QWidget` while lupdate files the message under the class
  it was written in, and the translation is never found.
- Keep a sentence whole, with `%1` where a value goes. Never build one from
  translated pieces: languages order their words differently.
- Never find or compare a widget by its text, which changes with the
  language. Give it a name with `setObjectName()`, or compare by data.
- After adding or changing a string, run
  `cmake --build build --target MihonQT_lupdate` and translate what it added
  in every `translations/mihonqt_*.ts`. The tests fail on a message left
  untranslated; CI fails on a catalog left behind the sources, or on a `tr()`
  that cannot be asked for at run time.

## Development Setup

1. Clone the repository: `git clone --recursive https://github.com/fam007e/mihonQT.git`
2. Install dependencies (Qt6, etc.).
3. Build using CMake:
   ```bash
   cmake -B build -S .
   cmake --build build
   ```

Thank you for your contributions!
