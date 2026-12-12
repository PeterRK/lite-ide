package main

import (
	"bufio"
	"errors"
	"fmt"
	"go/ast"
	"go/doc"
	"go/parser"
	"go/token"
	"os"
	"os/exec"
	"os/signal"
	"path/filepath"
	"regexp"
	"strings"
	"unicode"
	"unicode/utf8"
)

func main() {
	if err := run(os.Args[1:]); err != nil {
		var childError *exec.ExitError
		if errors.As(err, &childError) && childError.ExitCode() >= 0 {
			os.Exit(childError.ExitCode())
		}
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}

func run(args []string) error {
	if len(args) >= 2 {
		switch args[0] {
		case "test-pattern":
			if len(args) == 2 {
				return printTestPattern(args[1])
			}
		case "run-terminal":
			return runInTerminal(args[1], args[2:])
		case "open-mac-terminal":
			return openMacTerminal("/usr/bin/open", args[1], args[2:])
		}
	}
	return errors.New("usage: liteide-go test-pattern <file> | run-terminal <program> [arguments...] | open-mac-terminal <program> [arguments...]")
}

func printTestPattern(fileName string) error {
	if !strings.HasSuffix(fileName, "_test.go") {
		return fmt.Errorf("select a _test.go file: %s", fileName)
	}
	file, err := parser.ParseFile(token.NewFileSet(), fileName, nil, parser.ParseComments|parser.SkipObjectResolution)
	if err != nil {
		return err
	}

	var names []string
	for _, decl := range file.Decls {
		fn, ok := decl.(*ast.FuncDecl)
		if !ok || fn.Recv != nil {
			continue
		}
		name := fn.Name.Name
		if name == "TestMain" && isTestHarness(fn) {
			continue
		}
		if hasTestPrefix(name, "Test") || hasTestPrefix(name, "Fuzz") {
			names = append(names, regexp.QuoteMeta(name))
		}
	}
	for _, example := range doc.Examples(file) {
		if example.Output != "" || example.EmptyOutput {
			names = append(names, regexp.QuoteMeta("Example"+example.Name))
		}
	}
	if len(names) == 0 {
		// A valid file without -run targets has an empty pattern. The IDE
		// reports it as skipped, without invoking go test with an empty filter.
		return nil
	}
	_, err = fmt.Fprintf(os.Stdout, "^(%s)$\n", strings.Join(names, "|"))
	return err
}

// TestMain(*testing.M) wraps the package tests. TestMain(*testing.T) is a regular test.
func isTestHarness(fn *ast.FuncDecl) bool {
	params := fn.Type.Params.List
	if len(params) != 1 {
		return false
	}
	ptr, ok := params[0].Type.(*ast.StarExpr)
	if !ok {
		return false
	}
	switch typ := ptr.X.(type) {
	case *ast.SelectorExpr:
		return typ.Sel.Name == "M"
	case *ast.Ident:
		return typ.Name == "M"
	}
	return false
}

func hasTestPrefix(name, prefix string) bool {
	suffix, ok := strings.CutPrefix(name, prefix)
	if !ok {
		return false
	}
	next, _ := utf8.DecodeRuneInString(suffix)
	return !unicode.IsLower(next)
}

func runInTerminal(program string, args []string) error {
	localPath, err := filepath.Abs(program)
	if err != nil {
		return err
	}
	path, err := exec.LookPath(localPath)
	if err != nil {
		path, err = exec.LookPath(program)
	}
	if err == nil {
		cmd := exec.Command(path, args...)
		cmd.Stdin, cmd.Stdout, cmd.Stderr = os.Stdin, os.Stdout, os.Stderr
		interrupted := make(chan os.Signal, 1)
		// The target receives terminal interrupts in the same foreground process group.
		signal.Notify(interrupted, os.Interrupt)
		fmt.Fprintln(os.Stdout, "Starting", path)
		err = cmd.Run()
		signal.Stop(interrupted)
	}
	if err == nil {
		fmt.Fprintln(os.Stdout, "Process exited with status 0")
	} else {
		fmt.Fprintln(os.Stderr, "Process:", err)
	}
	fmt.Fprintln(os.Stdout, "Press Enter to close")
	_, _ = bufio.NewReader(os.Stdin).ReadString('\n')
	return err
}

func openMacTerminal(launcher, program string, args []string) error {
	workDir, err := os.Getwd()
	if err != nil {
		return err
	}
	helper, err := os.Executable()
	if err != nil {
		return err
	}
	tempDir, err := filepath.Abs(os.TempDir())
	if err != nil {
		return err
	}
	script, err := os.CreateTemp(tempDir, "liteide-run-*.command")
	if err != nil {
		return err
	}
	path := script.Name()
	opened := false
	defer func() {
		if !opened {
			os.Remove(path)
		}
	}()

	command := append([]string{helper, "run-terminal", program}, args...)
	for i, arg := range command {
		command[i] = quoteShellArgument(arg)
	}
	_, writeErr := fmt.Fprintf(script, "#!/bin/sh\n/bin/rm -f %s\ncd %s || exit 1\nexec %s\n",
		quoteShellArgument(path), quoteShellArgument(workDir), strings.Join(command, " "))
	if err := errors.Join(writeErr, script.Close()); err != nil {
		return err
	}
	if err := os.Chmod(path, 0700); err != nil {
		return err
	}
	if output, err := exec.Command(launcher, "-a", "Terminal", path).CombinedOutput(); err != nil {
		return fmt.Errorf("open Terminal: %w %s", err, strings.TrimSpace(string(output)))
	}
	opened = true
	return nil
}

func quoteShellArgument(arg string) string {
	return "'" + strings.ReplaceAll(arg, "'", "'\\''") + "'"
}
