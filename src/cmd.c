// SPDX-License-Identifier: BSD-3-Clause

#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>

#include <fcntl.h>
#include <unistd.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cmd.h"
#include "utils.h"

#define READ 0
#define WRITE 1

/**
 * Internal change-directory command.
 */
static bool shell_cd(word_t *dir)
{
	/* TODO: Execute cd. */

	if (dir == NULL || dir->next_word != NULL)
		return 0;  // do nothing if 0 or 2+ arguments
	char *path = get_word(dir);

	if (chdir(path) == -1)
		return 1;

	return 0;
}

/**
 * Internal exit/quit command.
 */
static int shell_exit(void)
{
	/* TODO: Execute exit/quit. */

	return SHELL_EXIT; /* TODO: Replace with actual exit code. */
}

/**
 * Parse a simple command (internal, environment variable assignment,
 * external command).
 */
static int parse_simple(simple_command_t *s, int level, command_t *father)
{
	/* TODO: Sanity checks. */
	if (s == NULL)
		return 0;

	char *verb = get_word(s->verb);
	/* TODO: If builtin command, execute the command. */
	if (strcmp(verb, "cd") == 0) {
		int save_output_file = dup(STDOUT_FILENO);
		int save_error_file = dup(STDERR_FILENO);

		if (s->out != NULL) {
			// replace standard output with a file
			int output_file_descriptor;

			if ((s->io_flags & IO_OUT_APPEND) == IO_OUT_APPEND)
				output_file_descriptor = open(get_word(s->out),
											  O_WRONLY | O_CREAT | O_APPEND,
											  0644);
			else
				output_file_descriptor = open(get_word(s->out),
											  O_WRONLY | O_CREAT | O_TRUNC,
											  0644);
			dup2(output_file_descriptor, STDOUT_FILENO);
			close(output_file_descriptor);
		}
		int cd_return_value = shell_cd(s->params);

		dup2(save_output_file, STDOUT_FILENO);
		dup2(save_error_file, STDERR_FILENO);
		free(verb);
		return cd_return_value;
	}

	if (strcmp(verb, "exit") == 0 || strcmp(verb, "quit") == 0) {
		free(verb);
		return shell_exit();
	}

	/* TODO: If variable assignment, execute the assignment and return
	 * the exit status.
	 */
	if ((s->verb->next_part != NULL) && (s->verb->next_part->string[0] == '=')) {
		// assignment
		char *assignment_variable = s->verb->string;
		char *assignment_value = get_word(s->verb->next_part->next_part);
		int setenv_return_value = setenv(assignment_variable, assignment_value, 1);

		free(assignment_value);
		free(verb);
		return setenv_return_value;
	}

	/* TODO: If external command:
	 *   1. Fork new process
	 *     2c. Perform redirections in child
	 *     3c. Load executable in child
	 *   2. Wait for child
	 *   3. Return exit status
	 */

	int pid_new = fork();

	if (pid_new == 0) {
		if (s->in != NULL) {
			// replace standard input with a file
			int input_file_descriptor = open(get_word(s->in), O_RDONLY);

			dup2(input_file_descriptor, STDIN_FILENO);
			close(input_file_descriptor);
		}
		if (s->out != NULL) {
			// replace standard output with a file
			int output_file_descriptor;

			if ((s->io_flags & IO_OUT_APPEND) == IO_OUT_APPEND)
				output_file_descriptor = open(get_word(s->out),
											  O_WRONLY | O_CREAT | O_APPEND,
											  0644);
			else
				output_file_descriptor = open(get_word(s->out),
											  O_WRONLY | O_CREAT | O_TRUNC,
											  0644);
			dup2(output_file_descriptor, STDOUT_FILENO);
			close(output_file_descriptor);
		}
		if (s->err != NULL) {
			if (s->err == s->out) {
				dup2(STDOUT_FILENO, STDERR_FILENO);
			} else {
				int error_file_descriptor;

				if ((s->io_flags & IO_ERR_APPEND) == IO_ERR_APPEND)
					error_file_descriptor = open(get_word(s->err),
												 O_WRONLY | O_CREAT | O_APPEND,
												 0644);
				else
					error_file_descriptor = open(get_word(s->err),
												 O_WRONLY | O_CREAT | O_TRUNC,
												 0644);
				dup2(error_file_descriptor, STDERR_FILENO);
				close(error_file_descriptor);
				// my girlfriend is the pearl in this shell
			}
		}
		int size;
		char **argv = get_argv(s, &size);

		if (execvp(argv[0], argv) == -1) {
			fprintf(stderr, "Execution failed for '%s'\n", get_word(s->verb));
			exit(-1);
		}

	} else {
		int proccess_return_status;

		waitpid(pid_new, &proccess_return_status, 0);
		return WEXITSTATUS(proccess_return_status);
	}

	return 0; /* TODO: Replace with actual exit status. */
}

/**
 * Process two commands in parallel, by creating two children.
 */
static bool run_in_parallel(command_t *cmd1, command_t *cmd2, int level,
							command_t *father)
{
	/* TODO: Execute cmd1 and cmd2 simultaneously. */
	int command1_return_value = -1, command2_return_value = -1;
	int pid_new1 = fork();

	if (pid_new1 == 0) {
		command1_return_value = parse_command(cmd1, level, father);
		exit(command1_return_value);
	}
	int pid_new2 = fork();

	if (pid_new2 == 0) {
		command2_return_value = parse_command(cmd2, level, father);
		exit(command2_return_value);
	}
	waitpid(pid_new1, &command1_return_value, 0);
	waitpid(pid_new2, &command2_return_value, 0);

	return command1_return_value & command2_return_value;
}

/**
 * Run commands by creating an anonymous pipe (cmd1 | cmd2).
 */
static bool run_on_pipe(command_t *cmd1, command_t *cmd2, int level,
						command_t *father)
{
	/* TODO: Redirect the output of cmd1 to the input of cmd2. */
	int command1_return_value = -1, command2_return_value = -1;
	int pipe_file_descriptors[2];

	if (pipe(pipe_file_descriptors) != 0)
		return true;

	pid_t pid_new1 = fork();

	if (pid_new1 == 0) {
		close(pipe_file_descriptors[STDIN_FILENO]);
		dup2(pipe_file_descriptors[STDOUT_FILENO], STDOUT_FILENO);
		close(pipe_file_descriptors[STDOUT_FILENO]);
		command1_return_value = parse_command(cmd1, level, father);
		exit(command1_return_value);
	}

	pid_t pid_new2 = fork();

	if (pid_new2 == 0) {
		close(pipe_file_descriptors[STDOUT_FILENO]);
		dup2(pipe_file_descriptors[0], STDIN_FILENO);
		close(pipe_file_descriptors[0]);
		command2_return_value = parse_command(cmd2, level, father);
		exit(command2_return_value);
	}

	close(pipe_file_descriptors[0]);
	close(pipe_file_descriptors[1]);

	waitpid(pid_new1, &command1_return_value, 0);
	waitpid(pid_new2, &command2_return_value, 0);

	// Return the exit code of the last command in the pipeline
	if (WIFEXITED(command2_return_value))
		return WEXITSTATUS(command2_return_value);
	return true;
}

/**
 * Parse and execute a command.
 */
int parse_command(command_t *c, int level, command_t *father)
{
	/* TODO: sanity checks */

	if (c->op == OP_NONE) {
		/* TODO: Execute a simple command. */
		return parse_simple(c->scmd, level, father);

		return 0; /* TODO: Replace with actual exit code of command. */
	}
	int return_value1, return_value2;

	switch (c->op) {
	case OP_SEQUENTIAL:
		/* TODO: Execute the commands one after the other. */
		return_value1 = parse_command(c->cmd1, level + 1, c);
		return_value2 = parse_command(c->cmd2, level + 1, c);
		return return_value2;

	case OP_PARALLEL:
		/* TODO: Execute the commands simultaneously. */
		return run_in_parallel(c->cmd1, c->cmd2, level + 1, c);

	case OP_CONDITIONAL_NZERO:
		/* TODO: Execute the second command only if the first one
		 * returns non zero.
		 */
		return_value1 = parse_command(c->cmd1, level + 1, c);
		if (return_value1 == 0)
			return return_value1;
		return_value2 = parse_command(c->cmd2, level + 1, c);
		return return_value2;

	case OP_CONDITIONAL_ZERO:
		/* TODO: Execute the second command only if the first one
		 * returns zero.
		 */
		return_value1 = parse_command(c->cmd1, level + 1, c);
		if (return_value1 != 0)
			return return_value1;
		return_value2 = parse_command(c->cmd2, level + 1, c);
		return return_value2;

	case OP_PIPE:
		/* TODO: Redirect the output of the first command to the
		 * input of the second.
		 */
		return run_on_pipe(c->cmd1, c->cmd2, level + 1, c);

	default:
		return SHELL_EXIT;
	}

	return 0; /* TODO: Replace with actual exit code of command. */
}
