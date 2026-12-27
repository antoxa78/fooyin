import { useState, useRef, useEffect } from "react";

interface FileMenuItem {
  label: string;
  shortcut?: string;
  onClick: () => void;
  divider?: boolean;
}

interface MenuBarProps {
  onOpenFiles: (files: File[]) => void;
  onOpenFolder: (files: File[]) => void;
}

export default function MenuBar({ onOpenFiles, onOpenFolder }: MenuBarProps) {
  const [openMenu, setOpenMenu] = useState<string | null>(null);
  const menuBarRef = useRef<HTMLDivElement>(null);
  const fileInputRef = useRef<HTMLInputElement>(null);
  const folderInputRef = useRef<HTMLInputElement>(null);

  // Close menu when clicking outside
  useEffect(() => {
    const handleClickOutside = (e: MouseEvent) => {
      if (menuBarRef.current && !menuBarRef.current.contains(e.target as Node)) {
        setOpenMenu(null);
      }
    };
    document.addEventListener("mousedown", handleClickOutside);
    return () => document.removeEventListener("mousedown", handleClickOutside);
  }, []);

  // Keyboard shortcut handler
  useEffect(() => {
    const handleKeyDown = (e: KeyboardEvent) => {
      if ((e.ctrlKey || e.metaKey) && e.key === "o") {
        e.preventDefault();
        if (e.shiftKey) {
          handleOpenFolder();
        } else {
          handleOpenFiles();
        }
      }
    };
    document.addEventListener("keydown", handleKeyDown);
    return () => document.removeEventListener("keydown", handleKeyDown);
  }, []);

  const handleOpenFiles = () => {
    setOpenMenu(null);
    fileInputRef.current?.click();
  };

  const handleOpenFolder = () => {
    setOpenMenu(null);
    folderInputRef.current?.click();
  };

  const handleFileInputChange = (e: React.ChangeEvent<HTMLInputElement>) => {
    const files = Array.from(e.target.files || []);
    if (files.length > 0) {
      onOpenFiles(files);
    }
    // Reset input so same file can be selected again
    e.target.value = "";
  };

  const handleFolderInputChange = (e: React.ChangeEvent<HTMLInputElement>) => {
    const files = Array.from(e.target.files || []);
    if (files.length > 0) {
      onOpenFolder(files);
    }
    e.target.value = "";
  };

  const fileMenuItems: FileMenuItem[] = [
    {
      label: "Open Files...",
      shortcut: "Ctrl+O",
      onClick: handleOpenFiles,
    },
    {
      label: "Open Folder...",
      shortcut: "Ctrl+Shift+O",
      onClick: handleOpenFolder,
    },
    {
      label: "",
      onClick: () => {},
      divider: true,
    },
    {
      label: "Close",
      shortcut: "Ctrl+W",
      onClick: () => setOpenMenu(null),
    },
  ];

  const menus: { name: string; items: FileMenuItem[] }[] = [
    { name: "File", items: fileMenuItems },
  ];

  return (
    <div ref={menuBarRef} className="relative">
      {/* Hidden file inputs */}
      <input
        ref={fileInputRef}
        type="file"
        multiple
        accept="audio/*,.mp3,.flac,.wav,.ogg,.m4a,.aac,.wma,.opus,.ape"
        className="hidden"
        onChange={handleFileInputChange}
      />
      <input
        ref={folderInputRef}
        type="file"
        multiple
        accept="audio/*,.mp3,.flac,.wav,.ogg,.m4a,.aac,.wma,.opus,.ape"
        className="hidden"
        {...({ webkitdirectory: "", directory: "", mozdirectory: "" } as React.InputHTMLAttributes<HTMLInputElement>)}
        onChange={handleFolderInputChange}
      />

      {/* Menu bar */}
      <div className="flex items-center gap-0.5 px-2 py-1 bg-gray-900/60 border-b border-gray-700/30">
        {menus.map((menu) => (
          <div key={menu.name} className="relative">
            <button
              onClick={() => setOpenMenu(openMenu === menu.name ? null : menu.name)}
              onMouseEnter={() => {
                if (openMenu) setOpenMenu(menu.name);
              }}
              className={`px-3 py-1 text-xs rounded transition-colors ${
                openMenu === menu.name
                  ? "bg-gray-700 text-white"
                  : "text-gray-400 hover:text-white hover:bg-gray-800"
              }`}
            >
              {menu.name}
            </button>

            {/* Dropdown */}
            {openMenu === menu.name && (
              <div className="absolute top-full left-0 mt-0.5 min-w-[200px] bg-gray-800 border border-gray-700 rounded-lg shadow-xl shadow-black/40 py-1 z-50 animate-in fade-in">
                {menu.items.map((item, idx) =>
                  item.divider ? (
                    <div key={idx} className="my-1 h-px bg-gray-700/50 mx-2" />
                  ) : (
                    <button
                      key={idx}
                      onClick={item.onClick}
                      className="w-full flex items-center justify-between px-3 py-1.5 text-xs text-gray-300 hover:bg-green-600/20 hover:text-white transition-colors"
                    >
                      <span>{item.label}</span>
                      {item.shortcut && (
                        <span className="text-[10px] text-gray-500 ml-6">{item.shortcut}</span>
                      )}
                    </button>
                  )
                )}
              </div>
            )}
          </div>
        ))}
      </div>
    </div>
  );
}
