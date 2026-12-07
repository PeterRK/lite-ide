# Gopls plugin

This plugin owns the persistent `gopls serve` process and the LSP document
state for Go editors. It provides completion, navigation, references,
implementations, diagnostics, hover, signature help, rename, formatting, code
actions, and import edits.

The service starts when a Go file needs language support and stops after the last Go editor closes. The Go SDK provides basic formatting, builds and tests with the service disabled.
