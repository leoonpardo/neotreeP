#include <gtkmm.h>
#include <filesystem>
#include <iostream>
#include <fstream>
#include <cstdlib>

namespace fs = std::filesystem;

class NeoTreeLite : public Gtk::Window {
public:
	NeoTreeLite() {
		set_title("NeoTree Lite");
		set_default_size(350, 600);

		// Usamos ListStore porque visualizamos un nivel a la vez (Lazy Loading)
		m_refListStore = Gtk::ListStore::create(m_columns);
		m_refFilter = Gtk::TreeModelFilter::create(m_refListStore);
		m_refFilter->set_visible_func(sigc::mem_fun(*this, &NeoTreeLite::on_filter_visible));

		m_treeView.set_model(m_refFilter);
		m_treeView.set_headers_visible(false);

		// Layout
		m_vbox.pack_start(m_searchEntry, Gtk::PACK_SHRINK);
		m_searchEntry.set_placeholder_text("Buscar en este nivel..."); 

		m_scrolledWindow.add(m_treeView);
		m_vbox.pack_start(m_scrolledWindow);
		add(m_vbox);

		// 3. Columna Visual
		auto col = Gtk::make_managed<Gtk::TreeViewColumn>();
		auto ren_pix = Gtk::make_managed<Gtk::CellRendererPixbuf>();
		auto ren_txt = Gtk::make_managed<Gtk::CellRendererText>();

		col->pack_start(*ren_pix, false);
		col->pack_start(*ren_txt, true);

		// CAMBIA ESTA LÍNEA:
		col->add_attribute(ren_pix->property_icon_name(), m_columns.m_col_icon); 
		// Antes decía property_stock_id()

		col->add_attribute(ren_txt->property_text(), m_columns.m_col_name);
		m_treeView.append_column(*col);
		// Columnas
		m_searchEntry.signal_changed().connect([this]() { m_refFilter->refilter(); });
		m_treeView.signal_row_activated().connect(sigc::mem_fun(*this, &NeoTreeLite::on_action_triggered));
		m_treeView.signal_key_press_event().connect(sigc::mem_fun(*this, &NeoTreeLite::on_key_press), false);

		init_root_from_clipboard();
		refresh_tree(); 
		show_all_children();
		m_searchEntry.hide();
	}

protected:
	struct ModelColumns : public Gtk::TreeModel::ColumnRecord {
		ModelColumns() { add(m_col_icon); add(m_col_name); add(m_col_path); add(m_is_dir); }
		Gtk::TreeModelColumn<Glib::ustring> m_col_icon;
		Gtk::TreeModelColumn<Glib::ustring> m_col_name;
		Gtk::TreeModelColumn<std::string> m_col_path;
		Gtk::TreeModelColumn<bool> m_is_dir;
	} m_columns;

	Gtk::Box m_vbox{Gtk::ORIENTATION_VERTICAL};
	Gtk::Entry m_searchEntry;
	Gtk::ScrolledWindow m_scrolledWindow;
	Gtk::TreeView m_treeView;
	Glib::RefPtr<Gtk::ListStore> m_refListStore;
	Glib::RefPtr<Gtk::TreeModelFilter> m_refFilter;
	fs::path m_current_root;

	void init_root_from_clipboard() {
		auto clipboard = Gtk::Clipboard::get(GDK_SELECTION_CLIPBOARD);
		Glib::ustring text = clipboard->wait_for_text();
		if (!text.empty()) {
			fs::path p(text.raw());
			if (fs::exists(p) && fs::is_directory(p)) {
				m_current_root = p;
				return;
			}
		}
		m_current_root = fs::current_path();
	}

	// Esta función es la clave: SOLO lee el nivel actual
	void refresh_tree() {
		m_refListStore->clear();
		set_title("NeoTree: " + m_current_root.string());
		
		try {
			// Iterador simple (no recursivo) para cargar solo lo necesario
			for (const auto& entry : fs::directory_iterator(m_current_root)) {
				auto row = *(m_refListStore->append());
				row[m_columns.m_col_name] = entry.path().filename().string();
				row[m_columns.m_col_path] = entry.path().string();
				
				bool is_dir = entry.is_directory();
				row[m_columns.m_is_dir] = is_dir;
				row[m_columns.m_col_icon] = is_dir ? "folder" : "text-x-generic";
			}
		} catch (const std::exception& e) {
			std::cerr << "Error accediendo a " << m_current_root << ": " << e.what() << std::endl;
		}
		
		// Seleccionar el primero automáticamente
		Gtk::TreeModel::Path first("0");
		if (m_refFilter->get_iter(first)) m_treeView.set_cursor(first);
	}

	void on_action_triggered(const Gtk::TreeModel::Path& path, Gtk::TreeViewColumn*) { 
		auto iter = m_refFilter->get_iter(path);
		if (iter) {
			fs::path p = (std::string)(*iter)[m_columns.m_col_path];
			if (fs::is_directory(p)) {
				m_current_root = p; // "Avanzar" de nivel 
				refresh_tree();     // Carga lazy del nuevo nivel
				m_searchEntry.set_text("");
				m_searchEntry.hide();
				m_treeView.grab_focus();
			} else {
				std::string cmd = "subl \"" + p.string() + "\" &";
				std::system(cmd.c_str());                         
			}
		}
	}
	void copiar_ruta_portapapeles(const std::string& texto) {
		std::string cmd = "echo -n \"" + texto + "\" | xclip -selection clipboard";
		if (system(cmd.c_str()) == 0 ) {
			std::cout << "ruta copiada" << std::endl;
		}else {
			std::cerr<<"Error: no se pudo copiar "<< std::endl; // 
		} 
	} 
	bool on_key_press(GdkEventKey* event) {
		// Retroceder de nivel (Backspace)
		Gtk::TreeModel::Path path; 
		Gtk::TreeViewColumn* col;
		m_treeView.get_cursor(path, col); 
		auto iter = m_refFilter->get_iter(path);
		
		if (event->keyval == GDK_KEY_BackSpace && !m_searchEntry.has_focus()) { 
			if (m_current_root.has_parent_path()) {
				m_current_root = m_current_root.parent_path();
				refresh_tree();
			}
			return true;
		}

		// Mostrar buscador (o)
		if (event->keyval == GDK_KEY_o || event->keyval == GDK_KEY_O) {
			m_searchEntry.show();
			m_searchEntry.grab_focus(); 
			return true;
		}

		if (event->keyval == GDK_KEY_space) {
			path.next(); // Incrementa el path (ej. de "0" a "1")
			if (m_refFilter->get_iter(path)) {
				m_treeView.set_cursor(path);
			}
			return true; // Indica que ya procesamos el evento a 
		}
 
		if (event -> keyval == GDK_KEY_l) {
			//verificar existe data_git.json 
			fs::path ruta_archivo =m_current_root / + "data_git.json"; 
			if (fs::exists(ruta_archivo)) {  
				std::string ruta_str = m_current_root.string(); 
				copiar_ruta_portapapeles(ruta_str);
				g_spawn_command_line_async("xgitNetx", NULL);
				hide();    
				return true;
			} else {
				Gtk::MessageDialog dialogo(*this, "no existe data_git.json", 
					false, Gtk::MESSAGE_QUESTION, Gtk::BUTTONS_YES_NO);
				dialogo.set_secondary_text("desea crear data_git.json ?");  
				int respuesta = dialogo.run();
				if (respuesta == Gtk::RESPONSE_YES) { 
					std::ofstream archivo(ruta_archivo); 
					if (archivo.is_open()) { 
						archivo << "{\n";
						archivo << "    \"url\" : \"maria\",\n";
						archivo << "    \"files_add\" : []\n"; // Corregido 'apallido' a 'apellido'    
						archivo << "}";
						archivo.close(); 
						refresh_tree(); 
					}
				}
			} 
		}	// Tecla TAB: Subir al elemento anterior 
		if (event->keyval == GDK_KEY_Tab) {
			if (path.prev()) { // Decrementa el path si es posible
				m_treeView.set_cursor(path);  
			}
			return true; // Evita que el foco salte fuera del TreeView
		} 
		// Escape para limpiar búsqueda y volver al árbol
		if (event->keyval == GDK_KEY_Escape) {
			m_searchEntry.set_text("");
			m_searchEntry.hide();
			m_treeView.grab_focus(); 
			return true;
		}
		if (event->keyval == GDK_KEY_b) {  
			create_item_prompt(false);
			return true;
		}
		if (event->keyval == GDK_KEY_m) {   
			create_item_prompt(true);
			return true;
		}
		if (event->keyval == GDK_KEY_u) {    
			delete_item_selected(iter);
			return true;
		}
		if (event->keyval == GDK_KEY_y) {
			hide(); // Esto cierra la ventana y termina la  
			return true;
		// Navegación de rutas
		}
		return false;
	}
	void create_item_prompt(bool is_directory) { 
		Gtk::Dialog dialog(is_directory ? "Nueva Carpeta" : "Nuevo Archivo", *this);
		dialog.add_button("Cancelar", Gtk::RESPONSE_CANCEL);
		dialog.add_button("Crear", Gtk::RESPONSE_OK);
		Gtk::Entry entry;
		entry.set_activates_default(true);
		dialog.get_content_area()->pack_start(entry, true, true, 10);
		dialog.show_all_children();

		if (dialog.run() == Gtk::RESPONSE_OK && !entry.get_text().empty()) {
			fs::path new_path = m_current_root / entry.get_text().raw(); 
			if (is_directory) fs::create_directory(new_path);
			else { std::ofstream(new_path).close(); }
			refresh_tree();
		}
	}

	void delete_item_selected(Gtk::TreeModel::iterator iter) {
		if (!iter) return;
		std::string path_str = (*iter)[m_columns.m_col_path];
		Gtk::MessageDialog confirm(*this, "¿Eliminar?", false, Gtk::MESSAGE_QUESTION, Gtk::BUTTONS_YES_NO);
		confirm.set_secondary_text(path_str);
		if (confirm.run() == Gtk::RESPONSE_YES) {
			fs::remove_all(path_str);
			refresh_tree();
		} 
	}
	bool on_filter_visible(const Gtk::TreeModel::const_iterator& iter) {
		Glib::ustring name = (*iter)[m_columns.m_col_name];
		Glib::ustring filter = m_searchEntry.get_text().lowercase();
		if (filter.empty()) return true;
		return name.lowercase().find(filter) != Glib::ustring::npos;
	}
};

int main(int argc, char* argv[]) {
	auto app = Gtk::Application::create(argc, argv, "org.gtkmm.neotreelite");
	NeoTreeLite window;
	return app->run(window);
}
