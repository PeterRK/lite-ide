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
		}
	}
	return errors.New("usage: liteide-go test-pattern <file> | run-terminal <program> [arguments...]")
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
		if hasTestPrefix(name, "Test") || hasTestPrefix(name, "Fuzz") || hasTestPrefix(name, "Benchmark") {
			names = append(names, regexp.QuoteMeta(name))
		}
	}
	for _, example := range doc.Examples(file) {
		if example.Output != "" || example.EmptyOutput {
			names = append(names, regexp.QuoteMeta("Example"+example.Name))
		}
	}
	if len(names) == 0 {
		return fmt.Errorf("no test functions or runnable examples found in %s", fileName)
	}
	_, err = fmt.Fprintf(os.Stdout, "^(%s)$\n", strings.Join(names, "|"))
	return err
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
