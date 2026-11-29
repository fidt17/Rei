using System;
using System.Windows.Input;
using Avalonia.Threading;
using MsBox.Avalonia;
using MsBox.Avalonia.Enums;
using ReiEditor.Models.ProjectManagement;
using ReiEditor.Models.ProjectManagement.Active;
using ReiEditor.Models.ProjectManagement.BookmarkedProjects;
using ReiEditor.Models.ProjectManagement.Deletion;
using ReiEditor.Models.Services.FileSystem;
using ReiEditor.Utils;
using ReiEditor.ViewModels.Common;

namespace ReiEditor.ViewModels.Windows.ProjectManagement;

public class ProjectsListElementViewModel : BaseViewModel
{
	public ICommand OpenProjectCommand { get; }
	
	public Project Project { get; }
	public ICommand RevealInFileExplorerCommand { get; }
    public ICommand RemoveFromListCommand { get; }
    public ICommand DeleteProjectCommand { get; }
    public string LastModified
    {
        get
        {
            var date = Project.LastEditTime;
            if (date == default) return "—";
            return (date.Kind == DateTimeKind.Utc ? date.ToLocalTime() : date).ToString("d");
        }
    }

	private readonly IFileExplorerProvider _fileExplorerProvider;
	private readonly IProjectDeletionService _projectDeletionService;
	private readonly IBookmarkedProjectsService _bookmarkedProjectsService;

#pragma warning disable CS8618
	public ProjectsListElementViewModel() { }
#pragma warning restore CS8618

	public ProjectsListElementViewModel(Project project, 
		IFileExplorerProvider fileExplorerProvider, 
		IProjectDeletionService projectDeletionService,
		IBookmarkedProjectsService bookmarkedProjectsService,
		IActiveProjectService activeProjectService)
	{
		_fileExplorerProvider = fileExplorerProvider;
		_projectDeletionService = projectDeletionService;
		_bookmarkedProjectsService = bookmarkedProjectsService;
		
		Project = project;
		RevealInFileExplorerCommand = new RelayCommand(RevealInFileExplorer);
		RemoveFromListCommand = new RelayCommand(RemoveFromList);
		DeleteProjectCommand = new RelayCommand(DeleteProject);

		OpenProjectCommand = new RelayCommand(() => activeProjectService.OpenProject(Project));
	}

	private void RevealInFileExplorer() => _fileExplorerProvider.OpenDirectory(Project.GetDirectoryPath());

    private void RemoveFromList() => _bookmarkedProjectsService.RemoveProject(Project);

	private void DeleteProject()
	{
		var title = "Project Deletion";
		var text = $"Are you sure you want to delete {Project.ProjectName}?";
		var confirmDialog = MessageBoxManager.GetMessageBoxStandard(title, text, ButtonEnum.YesNo);

		Dispatcher.UIThread.InvokeAsync(async () =>
		{
			var result = await confirmDialog.ShowAsync();

			if (result == ButtonResult.Yes)
			{
				_projectDeletionService.DeleteProject(Project);
				RemoveFromList();
			}
		});
	}
}
