package com.ocrpro.app.data

import android.content.Context
import androidx.room.Dao
import androidx.room.Database
import androidx.room.Entity
import androidx.room.Insert
import androidx.room.OnConflictStrategy
import androidx.room.PrimaryKey
import androidx.room.Query
import androidx.room.Room
import androidx.room.RoomDatabase
import kotlinx.coroutines.flow.Flow
import java.io.File

@Entity(tableName = "documents")
data class DocumentEntity(
    @PrimaryKey val path: String,
    val title: String,
    val pageCount: Int,
    val nodeCount: Int,
    val reviewCount: Int,
    val sourceType: String,
    val updatedAt: Long,
)

@Entity(tableName = "nodes")
data class NodeEntity(
    @PrimaryKey(autoGenerate = true) val id: Long = 0,
    val docPath: String,
    val pageIndex: Int,
    val nodeId: String,
    val text: String,
    val needsReview: Boolean,
    val confidence: Double,
)

@Dao
interface LibraryDao {
    @Query("SELECT * FROM documents ORDER BY updatedAt DESC")
    fun observeDocuments(): Flow<List<DocumentEntity>>

    @Query("SELECT * FROM nodes WHERE text LIKE '%' || :query || '%' ORDER BY docPath, pageIndex LIMIT 100")
    suspend fun searchNodes(query: String): List<NodeEntity>

    @Insert(onConflict = OnConflictStrategy.REPLACE)
    suspend fun upsertDocument(document: DocumentEntity)

    @Query("DELETE FROM nodes WHERE docPath = :path")
    suspend fun deleteNodes(path: String)

    @Insert
    suspend fun insertNodes(nodes: List<NodeEntity>)

    @Query("DELETE FROM documents WHERE path = :path")
    suspend fun deleteDocument(path: String)
}

@Database(entities = [DocumentEntity::class, NodeEntity::class], version = 1, exportSchema = false)
abstract class AppDatabase : RoomDatabase() {
    abstract fun libraryDao(): LibraryDao

    companion object {
        @Volatile
        private var instance: AppDatabase? = null

        fun get(context: Context): AppDatabase =
            instance ?: synchronized(this) {
                instance ?: Room.databaseBuilder(
                    context.applicationContext, AppDatabase::class.java, "ocrpro-library.db"
                ).fallbackToDestructiveMigration().build().also { instance = it }
            }
    }
}

/** Indexes saved ODM JSON files into Room for library listing and full-text search. */
class LibraryRepository(private val context: Context) {
    private val dao = AppDatabase.get(context).libraryDao()

    fun observeDocuments(): Flow<List<DocumentEntity>> = dao.observeDocuments()

    suspend fun search(query: String): List<NodeEntity> =
        if (query.isBlank()) emptyList() else dao.searchNodes(query.trim())

    suspend fun indexDocument(file: File, json: String) {
        val doc = runCatching { OdmParser.parse(json) }.getOrNull()
        val title = doc?.title?.ifBlank { file.name } ?: file.name
        val nodes = doc?.pages?.flatMap { page ->
            page.nodes.map { node ->
                NodeEntity(
                    docPath = file.absolutePath,
                    pageIndex = node.pageIndex,
                    nodeId = node.id,
                    text = node.text,
                    needsReview = node.needsReview,
                    confidence = node.confidence,
                )
            }
        } ?: emptyList()
        dao.deleteNodes(file.absolutePath)
        if (nodes.isNotEmpty()) dao.insertNodes(nodes)
        dao.upsertDocument(
            DocumentEntity(
                path = file.absolutePath,
                title = title,
                pageCount = doc?.pages?.size ?: 0,
                nodeCount = nodes.size,
                reviewCount = doc?.reviewCount ?: 0,
                sourceType = "image",
                updatedAt = System.currentTimeMillis(),
            )
        )
    }

    suspend fun remove(path: String) {
        dao.deleteNodes(path)
        dao.deleteDocument(path)
    }
}
