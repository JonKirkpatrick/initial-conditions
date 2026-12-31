#include "core/ChildProgram.h"

#include <cerrno>
#include <chrono>
#include <csignal>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

extern char** environ;

bool ChildProgram::start(const std::vector<std::string>& arguments, const std::string& line)
{
    stop();

    int input[2], output[2];
    if (pipe(input) != 0) return false;
    if (pipe(output) != 0)
    {
        close(input[0]), close(input[1]);
        return false;
    }
    for (const int end : { input[0], input[1], output[0], output[1] }) fcntl(end, F_SETFD, FD_CLOEXEC);

    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init(&files);
    posix_spawn_file_actions_adddup2(&files, input[0], STDIN_FILENO);
    posix_spawn_file_actions_adddup2(&files, output[1], STDOUT_FILENO);

    posix_spawnattr_t settings;
    posix_spawnattr_init(&settings);
    posix_spawnattr_setflags(&settings, POSIX_SPAWN_SETPGROUP); // A group of its own, to stop all of it at once
    posix_spawnattr_setpgroup(&settings, 0);

    std::vector<char*> words;
    for (const std::string& argument : arguments) words.push_back(const_cast<char*>(argument.c_str()));
    words.push_back(nullptr);
    const int error = posix_spawnp(&m_id, words[0], &files, &settings, words.data(), environ);
    posix_spawn_file_actions_destroy(&files);
    posix_spawnattr_destroy(&settings);

    m_input  = input[1];
    m_output = output[0];
    if (error == 0 && !line.empty())
    {
        // Our end of the other side is still open, so this can't fail because the program is gone already
        fcntl(m_input, F_SETFL, O_NONBLOCK);
        const std::string whole = line + "\n";
        (void)!write(m_input, whole.data(), whole.size());
    }
    close(input[0]);
    close(output[1]);
    fcntl(m_output, F_SETFL, O_NONBLOCK);
    if (error == 0) return true;

    m_id = 0;
    closePipes();
    return false;
}

std::vector<std::string> ChildProgram::read()
{
    std::vector<std::string> lines;
    if (m_id <= 0) return lines;

    char    part[4096];
    ssize_t count;
    while ((count = ::read(m_output, part, sizeof(part))) > 0) m_unfinished.append(part, count);
    const bool isOver = count == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR);

    for (std::size_t end; (end = m_unfinished.find('\n')) != std::string::npos; m_unfinished.erase(0, end + 1))
        lines.push_back(m_unfinished.substr(0, end));
    if (isOver) stop();
    return lines;
}

void ChildProgram::stop()
{
    if (m_id > 0)
    {
        kill(-m_id, SIGTERM);
        bool isGone = false;
        for (int i = 0; i < 50 && !isGone; ++i)
        {
            isGone = waitpid(m_id, nullptr, WNOHANG) != 0;
            if (!isGone) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        if (!isGone)
        {
            kill(-m_id, SIGKILL);
            waitpid(m_id, nullptr, 0);
        }
    }
    m_id = 0;
    m_unfinished.clear();
    closePipes();
}

void ChildProgram::closePipes()
{
    if (m_input >= 0) close(m_input);
    if (m_output >= 0) close(m_output);
    m_input = m_output = -1;
}
